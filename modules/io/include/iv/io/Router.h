#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

#include "iv/base/Clock.h"
#include "iv/base/Handler.h"
#include "iv/base/Looper.h"
#include "iv/io/DeviceFeature.h"
#include "iv/io/Effect.h"
#include "iv/io/Envelope.h"
#include "iv/io/FeatureHost.h"
#include "iv/io/Outbox.h"
#include "iv/io/Reply.h"
#include "iv/ports/Executor.h"
#include "iv/ports/Reactor.h"

namespace iv::io {

// The executors that tasks go to, by role.
struct Executors {
  ports::Executor& cpu;
  ports::Executor& file;
};

// The path from other threads into the looper. It closes with the router, so
// that a late result is dropped, not given to a router that is gone.
class RouterLane {
 public:
  explicit RouterLane(base::Looper<Envelope>& i_looper) : m_looper(&i_looper) {}

  // Any thread. Returns false, and drops the envelope, once closed.
  bool post(Envelope i_envelope);
  void close();

 private:
  std::mutex m_mutex;
  base::Looper<Envelope>* m_looper;  // null once closed
};

// The handler of the loop's looper. It holds the features of the loop, gives
// each envelope to its feature's host, and does the effects of the features.
//
// Desktop: looper.loop(router) on the loop's thread. Web: looper.loopOnce(
// router) on the main thread, until it returns false.
//
// Each channel that a feature opens gets a serial number of the router for
// the reactor. An event of a channel that was closed since, even one opened
// again with the same number, is dropped.
class Router final : public base::Handler<Envelope>,
                     public ports::IoSink,
                     private EffectSink {
 public:
  // A step longer than this is reported in a debug build.
  static constexpr base::Clock::duration LONG_STEP =
      std::chrono::milliseconds(4);

  // All must outlive the router. Sets itself as the reactor's sink.
  Router(base::Looper<Envelope>& o_looper, ports::Reactor& o_reactor,
         Executors i_executors);
  Router(const Router&) = delete;
  Router& operator=(const Router&) = delete;
  // Closes the lane: results that come later are dropped.
  ~Router() override;

  // Holds a new feature, whose state i_make makes from the feature's Reply.
  // Call it before the loop runs, or on the loop's thread.
  template <DeviceFeature F, class MakeState>
  FeatureHandle<F> add(Outbox<typename F::Event>& o_outbox,
                       MakeState&& i_make) {
    const auto id = static_cast<uint32_t>(m_hosts.size() + 1U);
    Reply<typename F::Msg> self(std::make_shared<HostReply<F>>(m_lane, id));
    EffectSink& effects = *this;  // a private base, seen only from here
    auto host = std::make_unique<FeatureHost<F>>(
        effects, id, std::forward<MakeState>(i_make)(std::move(self)),
        o_outbox);
    m_hosts.push_back(std::move(host));
    return FeatureHandle<F>{id};
  }

  // Any thread. After the router is gone, the message is dropped.
  template <DeviceFeature F>
  void post(const FeatureHandle<F> i_to, typename F::Msg i_msg) {
    m_lane->post(Envelope{i_to.id, FeatureHost<F>::wrap(std::move(i_msg))});
  }

  // The state of a feature, for tests. On the loop's thread.
  template <DeviceFeature F>
  const typename F::State& stateOf(const FeatureHandle<F> i_of) const {
    return static_cast<const FeatureHost<F>&>(*m_hosts.at(i_of.id - 1U))
        .state();
  }

  void handle(Envelope i_envelope) noexcept override;

  // From the reactor, on the loop's thread.
  void deliver(ports::IoEvent i_event) override;

  // The steps longer than LONG_STEP so far.
  uint32_t longSteps() const { return m_longSteps; }

  // The channels that are open now.
  size_t openChannels() const { return m_channels.size(); }

 private:
  template <DeviceFeature F>
  class HostReply final : public ReplyTarget<typename F::Msg> {
   public:
    HostReply(std::shared_ptr<RouterLane> i_lane, const uint32_t i_id)
        : m_lane(std::move(i_lane)), m_id(i_id) {}
    void post(typename F::Msg i_msg) override {
      m_lane->post(Envelope{m_id, FeatureHost<F>::wrap(std::move(i_msg))});
    }

   private:
    std::shared_ptr<RouterLane> m_lane;
    uint32_t m_id;
  };

  class IoDelivery;
  class TimerDelivery;

  struct OpenChannel {
    uint32_t feature = 0U;
    uint32_t local = 0U;   // the feature's number
    uint32_t serial = 0U;  // the reactor's number
  };

  void perform(uint32_t i_feature, Effect i_effect) override;
  void stepped(base::Clock::duration i_took) override;

  // Gives an event of a channel to its feature, by the feature's number.
  void route(FeatureHostBase& o_host, ports::IoEvent i_event);

  // The open channel of a feature with its number, or null.
  OpenChannel* findLocal(uint32_t i_feature, uint32_t i_local);

  ports::ChannelKey keyOf(const OpenChannel& i_channel) const;

  void close(uint32_t i_feature, uint32_t i_local);

  base::Looper<Envelope>& m_looper;
  ports::Reactor& m_reactor;
  Executors m_executors;
  std::shared_ptr<RouterLane> m_lane;
  std::vector<std::unique_ptr<FeatureHostBase>> m_hosts;  // id - 1
  std::vector<OpenChannel> m_channels;
  uint32_t m_nextSerial = 1U;
  uint32_t m_longSteps = 0U;
};

}  // namespace iv::io
