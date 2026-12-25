#pragma once

#include <chrono>

namespace iv::base {

// The clock of loopers and their timers. It never goes back.
using Clock = std::chrono::steady_clock;

}  // namespace iv::base
