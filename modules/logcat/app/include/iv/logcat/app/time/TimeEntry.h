#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "iv/logcat/core/TimeLimits.h"

namespace iv::logcat {

enum TimeSide : uint8_t {
  TIME_SIDE_FROM = 0,
  TIME_SIDE_TO,
  TIME_SIDE_MAX,
};

// A limit as the user gives it. Both empty: there is no limit.
struct TimeEntry {
  std::string day;    // as the log writes it
  std::string clock;  // short or whole, such as "14:05"

  bool operator==(const TimeEntry&) const = default;
};

struct TimeEntries {
  TimeEntry from;
  TimeEntry to;

  bool operator==(const TimeEntries&) const = default;
};

// What the entries mean, with the days that were left out filled in.
struct TimeChoice {
  TimeEntries entries;
  TimeLimits limits;
};

// Why the entries are not taken.
struct TimeProblem {
  std::optional<TimeSide> side;  // the one at fault, if it is one
  std::string text;

  bool operator==(const TimeProblem&) const = default;
};

}  // namespace iv::logcat
