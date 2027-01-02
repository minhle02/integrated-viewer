#include "iv/io/Router.h"

#include <algorithm>
#include <chrono>
#include <exception>
#include <type_traits>
#include <utility>
#include <variant>

#include "iv/base/Log.h"
#include "iv/mvu/Overloaded.h"

namespace iv::io {

bool RouterLane::post(Envelope i_envelope) {
  {
    const std::lock_guard lock(m_mutex);
    if (m_looper != nullptr) {
      m_looper->post(std::move(i_envelope));
      return true;
    }
  }
  return false;  // the envelope is destroyed here, outside the lock
}

void RouterLane::close() {
  const std::lock_guard lock(m_mutex);
  m_looper = nullptr;
}

// The event of a channel, on its way to the feature.
class Router::IoDelivery final : public Delivery {
 public:
  IoDelivery(Router& i_router, ports::IoEvent i_event)
      : m_router(i_router), m_event(std::move(i_event)) {}
  void deliverTo(FeatureHostBase& o_host) override {
    m_router.route(o_host, std::move(m_event));
  }

 private:
  Router& m_router;
  ports::IoEvent m_event;
};

class Router::TimerDelivery final : public Delivery {
 public:
  explicit TimerDelivery(const uint32_t i_timer) : m_timer(i_timer) {}
  void deliverTo(FeatureHostBase& o_host) override {
    o_host.timerFired(m_timer);
  }

 private:
  uint32_t m_timer;
};

Router::Router(base::Looper<Envelope>& o_looper, ports::Reactor& o_reactor,
               const Executors i_executors)
    : m_looper(o_looper),
      m_reactor(o_reactor),
      m_executors(i_executors),
      m_lane(std::make_shared<RouterLane>(o_looper)) {
  m_reactor.setSink(*this);
}

Router::~Router() { m_lane->close(); }

void Router::handle(Envelope i_envelope) noexcept {
  try {
    try {
      if (i_envelope.feature == 0U || i_envelope.feature > m_hosts.size() ||
          !i_envelope.delivery) {
        IV_LOG_ERROR("an envelope for no feature: {}", i_envelope.feature);
        return;
      }
      i_envelope.delivery->deliverTo(*m_hosts[i_envelope.feature - 1U]);
    } catch (const std::exception& error) {
      // A feature's apply is pure: an error that escapes it is a bug.
      IV_LOG_FATAL("a feature of the loop failed: {}", error.what());
      std::terminate();
    }
  } catch (...) {
    std::terminate();  // the failure itself cannot be reported
  }
}

void Router::deliver(ports::IoEvent i_event) {
  const uint32_t feature = std::visit(
      [](const auto& i_one) { return i_one.channel.owner; }, i_event);
  m_looper.post(Envelope{
      feature, std::make_unique<IoDelivery>(*this, std::move(i_event))});
}

void Router::route(FeatureHostBase& o_host, ports::IoEvent i_event) {
  ports::ChannelKey& key = std::visit(
      [](auto& i_one) -> ports::ChannelKey& { return i_one.channel; }, i_event);
  const auto found =
      std::ranges::find_if(m_channels, [&key](const OpenChannel& i_open) {
        return i_open.feature == key.owner && i_open.serial == key.local;
      });
  if (found == m_channels.end()) {
    return;  // closed since
  }
  key.local = found->local;
  if (std::holds_alternative<ports::Closed>(i_event)) {
    m_channels.erase(found);
  }
  o_host.ioEvent(std::move(i_event));
}

void Router::perform(const uint32_t i_feature, Effect i_effect) {
  std::visit(
      mvu::Overloaded{
          [&](Open& i_open) {
            close(i_feature, i_open.channel);  // a number open again
            const OpenChannel opened{i_feature, i_open.channel, m_nextSerial};
            ++m_nextSerial;
            m_channels.push_back(opened);
            m_reactor.open(keyOf(opened), i_open.to);
          },
          [&](Send& i_send) {
            if (const OpenChannel* const open =
                    findLocal(i_feature, i_send.channel)) {
              m_reactor.send(keyOf(*open), std::move(i_send.bytes));
            }
          },
          [&](const CloseInput& i_close) {
            if (const OpenChannel* const open =
                    findLocal(i_feature, i_close.channel)) {
              m_reactor.closeInput(keyOf(*open));
            }
          },
          [&](const Close& i_close) { close(i_feature, i_close.channel); },
          [&](const PauseRead& i_pause) {
            if (const OpenChannel* const open =
                    findLocal(i_feature, i_pause.channel)) {
              m_reactor.pauseRead(keyOf(*open));
            }
          },
          [&](const ResumeRead& i_resume) {
            if (const OpenChannel* const open =
                    findLocal(i_feature, i_resume.channel)) {
              m_reactor.resumeRead(keyOf(*open));
            }
          },
          [&](const StartTimer& i_start) {
            m_looper.startTimer(
                base::TimerKey{i_feature, i_start.timer}, i_start.after,
                Envelope{i_feature,
                         std::make_unique<TimerDelivery>(i_start.timer)});
          },
          [&](const CancelTimer& i_cancel) {
            m_looper.cancelTimer(base::TimerKey{i_feature, i_cancel.timer});
          },
          [&](const UseAdb& i_use) { m_reactor.useAdb(i_use.remote); },
          [&](const ServeAdb& i_serve) {
            if (const OpenChannel* const open =
                    findLocal(i_feature, i_serve.channel)) {
              m_reactor.serveAdbFrom(keyOf(*open));
            }
          },
          [&](const ServeService& i_serve) {
            if (!i_serve.channel) {
              m_reactor.serveFrom(i_serve.service, std::nullopt);
            } else if (const OpenChannel* const open =
                           findLocal(i_feature, *i_serve.channel)) {
              m_reactor.serveFrom(i_serve.service, keyOf(*open));
            }
          },
          [&](Submit& i_submit) {
            ports::Executor& executor = i_submit.on == EXECUTOR_ROLE_FILE
                                            ? m_executors.file
                                            : m_executors.cpu;
            executor.post(std::move(i_submit.task));
          },
      },
      i_effect);
}

void Router::stepped(const base::Clock::duration i_took) {
  if (i_took <= LONG_STEP) {
    return;
  }
  ++m_longSteps;
#ifndef NDEBUG
  IV_LOG_WARNING(
      "a step of the loop took {} us",
      std::chrono::duration_cast<std::chrono::microseconds>(i_took).count());
#endif
}

Router::OpenChannel* Router::findLocal(const uint32_t i_feature,
                                       const uint32_t i_local) {
  const auto found =
      std::ranges::find_if(m_channels, [&](const OpenChannel& i_open) {
        return i_open.feature == i_feature && i_open.local == i_local;
      });
  return found == m_channels.end() ? nullptr : &*found;
}

ports::ChannelKey Router::keyOf(const OpenChannel& i_channel) const {
  return ports::ChannelKey{i_channel.feature, i_channel.serial};
}

void Router::close(const uint32_t i_feature, const uint32_t i_local) {
  const auto found =
      std::ranges::find_if(m_channels, [&](const OpenChannel& i_open) {
        return i_open.feature == i_feature && i_open.local == i_local;
      });
  if (found == m_channels.end()) {
    return;
  }
  m_reactor.close(keyOf(*found));
  m_channels.erase(found);
}

}  // namespace iv::io
