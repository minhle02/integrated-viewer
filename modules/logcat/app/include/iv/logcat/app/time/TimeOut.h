#pragma once

#include <cstdint>
#include <variant>

#include "iv/logcat/core/TimeLimits.h"

// What the time filter asks of its parent.

namespace iv::logcat {

// Ask the engine for the days of the log, and send TimeDaysListed.
struct TimeDaysWanted {
  uint64_t ticket = 0U;
};
// Give the engine these limits, and send TimeReplied with its answer.
struct TimeSubmitted {
  TimeLimits limits;
};

using TimeOut = std::variant<TimeDaysWanted, TimeSubmitted>;

}  // namespace iv::logcat
