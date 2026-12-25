#pragma once

#include <cstdint>

namespace iv::base {

// The name of a looper's timer. A new timer with the same name takes the place
// of the old one.
struct TimerKey {
  uint32_t owner = 0U;  // who started it, such as a feature of a loop
  uint32_t local = 0U;  // the owner's own number for it
};

}  // namespace iv::base
