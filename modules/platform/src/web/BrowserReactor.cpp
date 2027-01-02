#include "iv/platform/BrowserReactor.h"

#include <emscripten/em_macros.h>
#include <emscripten/eventloop.h>
#include <emscripten/proxying.h>
#include <emscripten/threading.h>

#include <algorithm>
#include <cassert>
#include <chrono>
#include <utility>
#include <variant>
#include <vector>

extern "C" {

// In BrowserAdb.js.
int32_t ivWebAdbOffered();

// In BrowserReactor.js.
void ivWebReactorOpen(void* i_reactor, uint32_t i_owner, uint32_t i_local,
                      double i_patienceMs);
void ivWebReactorSend(void* i_reactor, uint32_t i_owner, uint32_t i_local,
                      const void* i_source, uint32_t i_length,
                      double i_patienceMs);
void ivWebReactorPause(uint32_t i_owner, uint32_t i_local, int32_t i_paused);
void ivWebReactorClose(uint32_t i_owner, uint32_t i_local);
void ivWebReactorForget(void* i_reactor);
void ivWebReactorWakeAt(void* i_reactor, double i_delayMs);

EMSCRIPTEN_KEEPALIVE void ivWebReactorOpened(void* const o_reactor,
                                             const uint32_t i_owner,
                                             const uint32_t i_local) {
  static_cast<iv::platform::BrowserReactor*>(o_reactor)->opened(
      iv::ports::ChannelKey{i_owner, i_local});
}

EMSCRIPTEN_KEEPALIVE void ivWebReactorReceived(void* const o_reactor,
                                               const uint32_t i_owner,
                                               const uint32_t i_local,
                                               const void* const i_bytes,
                                               const uint32_t i_length) {
  static_cast<iv::platform::BrowserReactor*>(o_reactor)->received(
      iv::ports::ChannelKey{i_owner, i_local},
      std::span(static_cast<const std::byte*>(i_bytes), i_length));
}

EMSCRIPTEN_KEEPALIVE void ivWebReactorSent(void* const o_reactor,
                                           const uint32_t i_owner,
                                           const uint32_t i_local) {
  static_cast<iv::platform::BrowserReactor*>(o_reactor)->sent(
      iv::ports::ChannelKey{i_owner, i_local});
}

// i_why is null for an end of the other side.
EMSCRIPTEN_KEEPALIVE void ivWebReactorClosed(void* const o_reactor,
                                             const uint32_t i_owner,
                                             const uint32_t i_local,
                                             const char* const i_why) {
  static_cast<iv::platform::BrowserReactor*>(o_reactor)->closed(
      iv::ports::ChannelKey{i_owner, i_local}, i_why);
}

EMSCRIPTEN_KEEPALIVE void ivWebReactorTimerFired(void* const o_reactor) {
  // The reactor's destructor clears its timer, so the reactor is alive.
  static_cast<iv::platform::BrowserReactor*>(o_reactor)->timerFired();
}

}  // extern "C"

namespace iv::platform {

bool BrowserReactor::isOffered() { return ivWebAdbOffered() != 0; }

BrowserReactor::BrowserReactor(const BrowserTimes& i_times)
    : m_times(i_times), m_target(std::make_shared<Target>(Target{this})) {}

BrowserReactor::~BrowserReactor() {
  assert(emscripten_is_main_runtime_thread());
  m_target->reactor = nullptr;
  ivWebReactorForget(this);
}

void BrowserReactor::setPump(std::function<void()> i_pump) {
  m_pump = std::move(i_pump);
}

void BrowserReactor::wakeAt(
    const std::optional<base::Clock::time_point> i_deadline) {
  assert(emscripten_is_main_runtime_thread());
  if (!i_deadline) {
    ivWebReactorWakeAt(this, -1.0);
    return;
  }
  const auto left = std::chrono::ceil<std::chrono::milliseconds>(
      *i_deadline - base::Clock::now());
  ivWebReactorWakeAt(this,
                     static_cast<double>(std::max<int64_t>(left.count(), 0)));
}

void BrowserReactor::wait(std::optional<base::Clock::time_point>) {
  assert(false && "the web's loop does not sleep");
}

void BrowserReactor::wake() {
  if (m_scheduled.exchange(true)) {
    return;  // a run is asked for already
  }
  // The copy goes with the run, which deletes it.
  auto* const target = new std::shared_ptr<Target>(m_target);
  if (emscripten_is_main_runtime_thread()) {
    // Not now: the caller may be inside the pump.
    emscripten_set_timeout(&BrowserReactor::run, 0.0, target);
  } else if (emscripten_proxy_async(emscripten_proxy_get_system_queue(),
                                    emscripten_main_runtime_thread_id(),
                                    &BrowserReactor::run, target) == 0) {
    delete target;  // the main thread is gone
  }
}

void BrowserReactor::setSink(ports::IoSink& i_sink) { m_sink = &i_sink; }

void BrowserReactor::open(const ports::ChannelKey i_channel,
                          const ports::Endpoint& i_to) {
  assert(emscripten_is_main_runtime_thread());
  if (!std::holds_alternative<ports::AdbServer>(i_to)) {
    // Not from here: the owner may be inside the pump.
    m_refused.emplace_back(ports::Closed{
        i_channel,
        base::Error{base::ERROR_CODE_IO, "a web page cannot start a program"},
        std::nullopt});
    wake();
    return;
  }
  // The adb server, which the page's host reaches.
  ivWebReactorOpen(this, i_channel.owner, i_channel.local,
                   static_cast<double>(m_times.open.count()));
}

void BrowserReactor::send(const ports::ChannelKey i_channel,
                          std::vector<std::byte> i_bytes) {
  if (i_bytes.empty()) {
    return;
  }
  // The page copies the bytes before this returns.
  ivWebReactorSend(this, i_channel.owner, i_channel.local, i_bytes.data(),
                   static_cast<uint32_t>(i_bytes.size()),
                   static_cast<double>(m_times.write.count()));
}

void BrowserReactor::pauseRead(const ports::ChannelKey i_channel) {
  ivWebReactorPause(i_channel.owner, i_channel.local, 1);
}

void BrowserReactor::resumeRead(const ports::ChannelKey i_channel) {
  ivWebReactorPause(i_channel.owner, i_channel.local, 0);
}

void BrowserReactor::close(const ports::ChannelKey i_channel) {
  std::erase_if(m_refused, [i_channel](const ports::IoEvent& i_event) {
    const ports::ChannelKey key = std::get<ports::Closed>(i_event).channel;
    return key.owner == i_channel.owner && key.local == i_channel.local;
  });
  ivWebReactorClose(i_channel.owner, i_channel.local);
}

void BrowserReactor::opened(const ports::ChannelKey i_channel) {
  deliver(ports::Opened{i_channel});
}

void BrowserReactor::received(const ports::ChannelKey i_channel,
                              const std::span<const std::byte> i_bytes) {
  deliver(ports::Received{
      i_channel, std::vector<std::byte>(i_bytes.begin(), i_bytes.end())});
}

void BrowserReactor::sent(const ports::ChannelKey i_channel) {
  deliver(ports::Sent{i_channel});
}

void BrowserReactor::closed(const ports::ChannelKey i_channel,
                            const char* const i_why) {
  std::optional<base::Error> error;
  if (i_why != nullptr) {
    error = base::Error{base::ERROR_CODE_IO, i_why};
  }
  deliver(ports::Closed{i_channel, std::move(error), std::nullopt});
}

void BrowserReactor::run(void* const i_target) {
  const std::unique_ptr<std::shared_ptr<Target>> target(
      static_cast<std::shared_ptr<Target>*>(i_target));
  if ((*target)->reactor != nullptr) {
    (*target)->reactor->runPump();
  }
}

void BrowserReactor::timerFired() { runPump(); }

void BrowserReactor::runPump() {
  // A wake from here on asks for another run.
  m_scheduled = false;
  for (ports::IoEvent& refused : std::exchange(m_refused, {})) {
    deliver(std::move(refused));
  }
  if (m_pump) {
    m_pump();
  }
}

void BrowserReactor::deliver(ports::IoEvent i_event) {
  if (m_sink != nullptr) {
    m_sink->deliver(std::move(i_event));
  }
}

}  // namespace iv::platform
