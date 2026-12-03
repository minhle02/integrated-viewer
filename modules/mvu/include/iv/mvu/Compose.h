#pragma once

#include <utility>
#include <vector>

#include "iv/mvu/Feature.h"

namespace iv::mvu {

// How a feature holds others.
class Compose {
 public:
  // Applies a message to a child, whose state is a part of the parent's. The
  // state is moved out and back, not copied. Returns what the child asks.
  template <Feature F>
  static std::vector<typename F::Out> child(typename F::State& o_slot,
                                            const typename F::Msg& i_msg) {
    Step<typename F::State, typename F::Out> step =
        F::apply(std::move(o_slot), i_msg);
    o_slot = std::move(step.state);
    return std::move(step.out);
  }
};

}  // namespace iv::mvu
