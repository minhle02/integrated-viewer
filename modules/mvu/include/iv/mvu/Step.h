#pragma once

#include <vector>

namespace iv::mvu {

// What applying one message gives.
template <class State, class Out>
struct Step {
  State state;
  // What is asked of whoever applied the message, in this order.
  std::vector<Out> out;
};

}  // namespace iv::mvu
