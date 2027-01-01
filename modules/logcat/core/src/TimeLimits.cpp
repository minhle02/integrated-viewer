#include "iv/logcat/core/TimeLimits.h"

#include <cstddef>

namespace iv::logcat {
namespace {

// The number that these digits are, or nothing if one is not a digit.
std::optional<uint32_t> numberOf(const std::string_view i_digits) {
  uint32_t value = 0U;
  for (const char digit : i_digits) {
    if (digit < '0' || digit > '9') {
      return std::nullopt;
    }
    value = value * 10U + static_cast<uint32_t>(digit - '0');
  }
  return value;
}

constexpr size_t SHORT_DAY_SIZE = 5U;    // MM-DD
constexpr size_t LONG_DAY_SIZE = 10U;    // YYYY-MM-DD
constexpr size_t WHOLE_CLOCK_SIZE = 8U;  // HH:MM:SS
constexpr size_t MS_DIGITS = 3U;

std::optional<int32_t> msOf(const std::string_view i_clock) {
  if (i_clock.size() < WHOLE_CLOCK_SIZE || i_clock[2] != ':' ||
      i_clock[5] != ':') {
    return std::nullopt;
  }
  const auto hours = numberOf(i_clock.substr(0U, 2U));
  const auto minutes = numberOf(i_clock.substr(3U, 2U));
  const auto seconds = numberOf(i_clock.substr(6U, 2U));
  if (!hours || !minutes || !seconds || *minutes >= 60U || *seconds >= 60U) {
    return std::nullopt;
  }
  uint32_t ms = 0U;
  const std::string_view rest = i_clock.substr(WHOLE_CLOCK_SIZE);
  if (!rest.empty()) {
    if (rest.front() != '.') {
      return std::nullopt;
    }
    for (size_t at = 1U; at <= MS_DIGITS; ++at) {
      const auto digit = at < rest.size() ? numberOf(rest.substr(at, 1U)) : 0U;
      if (!digit) {
        return std::nullopt;
      }
      ms = ms * 10U + *digit;
    }
  }
  return static_cast<int32_t>(
      ((*hours * 60U + *minutes) * 60U + *seconds) * 1000U + ms);
}

}  // namespace

bool TimePoints::isBefore(const TimePoint& i_one, const TimePoint& i_other) {
  if (i_one.year != 0U && i_other.year != 0U && i_one.year != i_other.year) {
    return i_one.year < i_other.year;
  }
  if (i_one.monthDay != i_other.monthDay) {
    return i_one.monthDay < i_other.monthDay;
  }
  return i_one.ms < i_other.ms;
}

std::optional<TimePoint> TimePoints::readDay(const std::string_view i_date) {
  std::string_view date = i_date;
  TimePoint point;
  if (date.size() == LONG_DAY_SIZE && date[4] == '-') {
    const auto year = numberOf(date.substr(0U, 4U));
    if (!year) {
      return std::nullopt;
    }
    point.year = *year;
    date.remove_prefix(5U);
  }
  if (date.size() != SHORT_DAY_SIZE || date[2] != '-') {
    return std::nullopt;
  }
  const auto month = numberOf(date.substr(0U, 2U));
  const auto day = numberOf(date.substr(3U, 2U));
  if (!month || !day) {
    return std::nullopt;
  }
  point.monthDay = *month * 100U + *day;
  return point;
}

std::optional<TimePoint> TimePoints::read(const std::string_view i_date,
                                          const std::string_view i_clock) {
  std::optional<TimePoint> point = readDay(i_date);
  const std::optional<int32_t> ms = msOf(i_clock);
  if (!point || !ms) {
    return std::nullopt;
  }
  point->ms = *ms;
  return point;
}

bool TimeLimits::contains(const TimePoint& i_time) const {
  const TimeLimits limits = comparedWith(i_time.year);
  const bool afterFrom =
      !limits.from || !TimePoints::isBefore(i_time, *limits.from);
  const bool beforeTo = !limits.to || !TimePoints::isBefore(*limits.to, i_time);
  return limits.isOverYear() ? afterFrom || beforeTo : afterFrom && beforeTo;
}

TimeLimits TimeLimits::comparedWith(const uint32_t i_year) const {
  TimeLimits limits = *this;
  if (i_year == 0U) {
    if (limits.from) {
      limits.from->year = 0U;
    }
    if (limits.to) {
      limits.to->year = 0U;
    }
  }
  return limits;
}

bool TimeLimits::isOverYear() const {
  return from && to && TimePoints::isBefore(*to, *from);
}

}  // namespace iv::logcat
