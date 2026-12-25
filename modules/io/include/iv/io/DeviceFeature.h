#pragma once

#include <concepts>
#include <variant>

#include "iv/io/Effect.h"
#include "iv/mvu/Feature.h"
#include "iv/ports/Reactor.h"

namespace iv::io {

// An mvu::Feature of the loop: its Out is an effect for the router or news for
// the app, its Event, and it takes the events of its channels and timers.
template <class F>
concept DeviceFeature =
    mvu::Feature<F> &&
    std::same_as<typename F::Out, std::variant<Effect, typename F::Event>> &&
    std::constructible_from<typename F::Msg, ports::IoEvent> &&
    std::constructible_from<typename F::Msg, TimerFired>;

// Names a feature that a router holds. Any thread may post to it.
template <class F>
struct FeatureHandle {
  uint32_t id = 0U;
};

}  // namespace iv::io
