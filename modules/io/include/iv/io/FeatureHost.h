#pragma once

#include <cstdint>
#include <memory>
#include <utility>
#include <variant>

#include "iv/base/Clock.h"
#include "iv/io/DeviceFeature.h"
#include "iv/io/Effect.h"
#include "iv/io/Envelope.h"
#include "iv/io/Outbox.h"
#include "iv/mvu/Step.h"
#include "iv/ports/Reactor.h"

namespace iv::io {

// What a router asks of the host of each feature, whatever its type.
class FeatureHostBase {
 public:
  virtual ~FeatureHostBase() = default;
  // The event of one of its channels, named by its own number.
  virtual void ioEvent(ports::IoEvent i_event) = 0;
  virtual void timerFired(uint32_t i_timer) = 0;
};

// What a host gives its effects to: the router.
class EffectSink {
 public:
  virtual ~EffectSink() = default;
  virtual void perform(uint32_t i_feature, Effect i_effect) = 0;
  // How long one apply took.
  virtual void stepped(base::Clock::duration i_took) = 0;
};

// Holds the state of one feature F of the loop, as mvu::Runtime holds the
// state of the app. It calls apply, gives each effect to the router, and puts
// each piece of news in the feature's outbox. Used on the loop's thread.
template <DeviceFeature F>
class FeatureHost final : public FeatureHostBase {
 public:
  using State = typename F::State;
  using Msg = typename F::Msg;
  using Event = typename F::Event;

  // i_effects and o_outbox must outlive the host.
  FeatureHost(EffectSink& i_effects, const uint32_t i_id, State i_state,
              Outbox<Event>& o_outbox)
      : m_effects(i_effects),
        m_id(i_id),
        m_state(std::move(i_state)),
        m_outbox(o_outbox) {}

  void deliver(Msg i_msg) {
    const base::Clock::time_point start = base::Clock::now();
    mvu::Step<State, typename F::Out> next =
        F::apply(std::move(m_state), std::move(i_msg));
    m_state = std::move(next.state);
    m_effects.stepped(base::Clock::now() - start);
    for (typename F::Out& out : next.out) {
      if (Effect* const effect = std::get_if<Effect>(&out)) {
        m_effects.perform(m_id, std::move(*effect));
      } else {
        m_outbox.put(std::get<Event>(std::move(out)));
      }
    }
  }

  void ioEvent(ports::IoEvent i_event) override {
    deliver(Msg(std::move(i_event)));
  }

  void timerFired(const uint32_t i_timer) override {
    deliver(Msg(TimerFired{i_timer}));
  }

  const State& state() const { return m_state; }

  // An envelope's content that gives i_msg to a host of F.
  static std::unique_ptr<Delivery> wrap(Msg i_msg) {
    return std::make_unique<MsgDelivery>(std::move(i_msg));
  }

 private:
  class MsgDelivery final : public Delivery {
   public:
    explicit MsgDelivery(Msg i_msg) : m_msg(std::move(i_msg)) {}
    void deliverTo(FeatureHostBase& o_host) override {
      static_cast<FeatureHost&>(o_host).deliver(std::move(m_msg));
    }

   private:
    Msg m_msg;
  };

  EffectSink& m_effects;
  uint32_t m_id;
  State m_state;
  Outbox<Event>& m_outbox;
};

}  // namespace iv::io
