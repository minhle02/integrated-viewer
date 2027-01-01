#pragma once

#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "iv/logcat/app/time/TimeEntry.h"
#include "iv/logcat/core/TimeLimits.h"

namespace iv::logcat {

// The time limits as text: what the user types, and what the app shows.
class TimeText {
 public:
  // i_days: the days of the log, in its order. A short time starts at its first
  // moment in From, and ends at its last one in To. A time with no day is of
  // the other limit's day, or else of the first or the last day of the log.
  static std::expected<TimeChoice, TimeProblem> read(
      const TimeEntries& i_entries, std::span<const std::string> i_days);

  // The day and the time of a text that is a whole timestamp, as a copied line
  // has it: "MM-DD HH:MM:SS.mmm", with a year or without, and whitespace
  // around it. Nothing if it is anything else.
  static std::optional<TimeEntry> readStamp(std::string_view i_text);

  // Whether there is nothing but whitespace in the text.
  static bool isBlank(std::string_view i_text);

  // The entries that give these limits, as short as they can be.
  static TimeEntries entries(const TimeLimits& i_limits);

  // For a button: the times on one day, or else the days. Empty with no limit.
  static std::string label(const TimeLimits& i_limits);

  // Both limits in full, in words. Empty with no limit.
  static std::string full(const TimeLimits& i_limits);

  // "MM-DD HH:MM:SS.mmm", with the year before it if there is one, and back.
  static std::string write(const TimePoint& i_point);
  static std::optional<TimePoint> parse(std::string_view i_text);
};

}  // namespace iv::logcat
