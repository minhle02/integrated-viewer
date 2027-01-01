#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "iv/logcat/core/LogLine.h"
#include "iv/logcat/core/TimeLimits.h"

namespace iv::logcat {

// How many lines of a block some limits let through, as far as its times say.
enum TimeReach : uint8_t {
  TIME_REACH_NONE = 0,
  TIME_REACH_SOME,  // or not known: the lines must be looked at
  TIME_REACH_ALL,
};

// The times of the lines of a block that are on one day.
struct DayTimes {
  std::string day;  // as written
  int32_t earliestMs = 0;
  int32_t latestMs = 0;
};

// What is known of the times of a block without its lines.
struct BlockTimes {
  std::vector<DayTimes> days;  // in the order they are first in the block
  bool known = true;           // false if a time of the block is not in days
  bool hasOther = false;       // some line has no time

  static BlockTimes of(std::span<const LogLine> i_lines);

  TimeReach reach(const TimeLimits& i_limits) const;
};

}  // namespace iv::logcat
