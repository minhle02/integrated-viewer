#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace iv::logcat {

// A day and a time of day, as a log has them.
struct TimePoint {
  uint32_t year = 0U;      // 0 if the log does not write it
  uint32_t monthDay = 0U;  // month * 100 + day
  int32_t ms = 0;          // of the day

  bool operator==(const TimePoint&) const = default;
};

// The times a line must be between, with both ends. The year counts only where
// both sides have one. A From that is later than To goes over the end of a
// year: a line passes if it is after From or before To.
struct TimeLimits {
  std::optional<TimePoint> from;
  std::optional<TimePoint> to;

  bool contains(const TimePoint& i_time) const;

  // The limits as times of this year, or of none, are compared with them: a
  // time without a year needs limits without one.
  TimeLimits comparedWith(uint32_t i_year) const;
  // Whether From is later than To.
  bool isOverYear() const;

  bool operator==(const TimeLimits&) const = default;
};

class TimePoints {
 public:
  // From the fields of a line: "MM-DD" or "YYYY-MM-DD", and "HH:MM:SS" with any
  // number of digits after a point, of which three count. Nothing if they are
  // not written so.
  static std::optional<TimePoint> read(std::string_view i_date,
                                       std::string_view i_clock);

  // A day, at its first moment.
  static std::optional<TimePoint> readDay(std::string_view i_date);

  // Whether i_one is before i_other. The year counts only if both have one.
  static bool isBefore(const TimePoint& i_one, const TimePoint& i_other);
};

}  // namespace iv::logcat
