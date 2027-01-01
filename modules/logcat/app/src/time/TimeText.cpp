#include "iv/logcat/app/time/TimeText.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <utility>

namespace iv::logcat {
namespace {

constexpr int32_t SECOND = 1000;
constexpr int32_t MINUTE = 60 * SECOND;
constexpr int32_t HOUR = 60 * MINUTE;
constexpr int32_t DAY = 24 * HOUR;

constexpr size_t MINUTE_SIZE = 5U;  // HH:MM
constexpr size_t SECOND_SIZE = 8U;  // HH:MM:SS
constexpr size_t CLOCK_SIZE = 12U;  // HH:MM:SS.mmm

constexpr std::string_view WHITESPACE = " \t\n\r\f\v";

std::string_view trimmed(const std::string_view i_text) {
  const size_t first = i_text.find_first_not_of(WHITESPACE);
  if (first == std::string_view::npos) {
    return {};
  }
  return i_text.substr(first, i_text.find_last_not_of(WHITESPACE) - first + 1U);
}

struct DigitCount {
  size_t least = 0U;
  size_t most = 0U;
};

// Takes the digits at the front, or nothing if there are too few.
std::optional<std::string_view> takeDigits(std::string_view& o_text,
                                           const DigitCount& i_count) {
  size_t size = 0U;
  while (size < o_text.size() && size < i_count.most && o_text[size] >= '0' &&
         o_text[size] <= '9') {
    ++size;
  }
  if (size < i_count.least) {
    return std::nullopt;
  }
  const std::string_view digits = o_text.substr(0U, size);
  o_text.remove_prefix(size);
  return digits;
}

int32_t numberOf(const std::string_view i_digits) {
  int32_t value = 0;
  for (const char digit : i_digits) {
    value = value * 10 + (digit - '0');
  }
  return value;
}

// The first or the last moment of the day that a typed time can mean, or
// nothing if it is not a time.
std::optional<int32_t> msOf(const std::string_view i_typed,
                            const TimeSide i_side) {
  std::string_view rest = trimmed(i_typed);
  // What the time covers beyond its first moment.
  int32_t covers = DAY;
  int32_t ms = 0;
  if (!rest.empty()) {
    const auto hours = takeDigits(rest, {1U, 2U});
    if (!hours || numberOf(*hours) > 23) {
      return std::nullopt;
    }
    ms = numberOf(*hours) * HOUR;
    covers = HOUR;
  }
  for (const int32_t unit : {MINUTE, SECOND}) {
    if (rest.empty()) {
      break;
    }
    if (rest.front() != ':') {
      return std::nullopt;
    }
    rest.remove_prefix(1U);
    const auto digits = takeDigits(rest, {2U, 2U});
    if (!digits || numberOf(*digits) > 59) {
      return std::nullopt;
    }
    ms += numberOf(*digits) * unit;
    covers = unit;
  }
  if (!rest.empty()) {
    if (covers != SECOND || rest.front() != '.') {
      return std::nullopt;
    }
    rest.remove_prefix(1U);
    const auto digits = takeDigits(rest, {1U, 3U});
    if (!digits || !rest.empty()) {
      return std::nullopt;
    }
    constexpr std::array<int32_t, 4> COVERED = {SECOND, 100, 10, 1};
    covers = COVERED.at(digits->size());
    ms += numberOf(*digits) * covers;
  }
  return i_side == TIME_SIDE_FROM ? ms : ms + covers - 1;
}

bool isSet(const TimeEntry& i_entry) {
  return !i_entry.day.empty() || !trimmed(i_entry.clock).empty();
}

std::string dayOf(const TimePoint& i_point) {
  return std::format("{:02}-{:02}", i_point.monthDay / 100U,
                     i_point.monthDay % 100U);
}

// "HH:MM:SS.mmm"
std::string clockOf(const TimePoint& i_point) {
  return std::format("{:02}:{:02}:{:02}.{:03}", i_point.ms / HOUR,
                     i_point.ms / MINUTE % 60, i_point.ms / SECOND % 60,
                     i_point.ms % SECOND);
}

bool isDayStart(const TimePoint& i_point) { return i_point.ms == 0; }
bool isDayEnd(const TimePoint& i_point) { return i_point.ms == DAY - 1; }

bool isSameDay(const TimePoint& i_one, const TimePoint& i_other) {
  return i_one.year == i_other.year && i_one.monthDay == i_other.monthDay;
}

// The point of one entry. Its day is filled in where it is left out.
std::expected<std::optional<TimePoint>, TimeProblem> pointOf(
    TimeEntry& o_entry, const TimeSide i_side, const std::string& i_otherDay,
    const std::span<const std::string> i_days) {
  if (!isSet(o_entry)) {
    o_entry = {};
    return std::nullopt;
  }
  const std::string_view name = i_side == TIME_SIDE_FROM ? "From" : "To";
  const std::optional<int32_t> ms = msOf(o_entry.clock, i_side);
  if (!ms) {
    return std::unexpected(TimeProblem{
        i_side, std::format("{} is not a time. Example: 14:05", name)});
  }
  if (o_entry.day.empty()) {
    if (!i_otherDay.empty()) {
      o_entry.day = i_otherDay;
    } else if (!i_days.empty()) {
      o_entry.day = i_side == TIME_SIDE_FROM ? i_days.front() : i_days.back();
    }
  }
  std::optional<TimePoint> point = TimePoints::readDay(o_entry.day);
  if (!point) {
    return std::unexpected(
        TimeProblem{i_side, std::format("{} needs a day of the log", name)});
  }
  point->ms = *ms;
  return point;
}

// Whether From comes after To in the log. Days that the log has not shown yet
// have no place, and are not judged.
bool isLater(const TimeChoice& i_choice,
             const std::span<const std::string> i_days) {
  const auto& [entries, limits] = i_choice;
  if (!limits.from || !limits.to) {
    return false;
  }
  if (entries.from.day == entries.to.day) {
    return limits.from->ms > limits.to->ms;
  }
  const auto from = std::ranges::find(i_days, entries.from.day);
  const auto to = std::ranges::find(i_days, entries.to.day);
  return from != i_days.end() && to != i_days.end() && to < from;
}

// The shortest text that msOf() reads back as this moment.
TimeEntry entryOf(const TimePoint& i_point, const TimeSide i_side) {
  TimeEntry entry;
  const std::string day = dayOf(i_point);
  entry.day =
      i_point.year == 0U ? day : std::format("{:04}-{}", i_point.year, day);
  const std::string clock = clockOf(i_point);
  for (const size_t size : {size_t{0U}, MINUTE_SIZE, SECOND_SIZE}) {
    if (msOf(std::string_view(clock).substr(0U, size), i_side) == i_point.ms) {
      entry.clock = clock.substr(0U, size);
      return entry;
    }
  }
  entry.clock = clock;
  return entry;
}

}  // namespace

std::expected<TimeChoice, TimeProblem> TimeText::read(
    const TimeEntries& i_entries, const std::span<const std::string> i_days) {
  TimeChoice choice{i_entries, {}};
  TimeEntries& entries = choice.entries;
  auto from = pointOf(entries.from, TIME_SIDE_FROM, i_entries.to.day, i_days);
  if (!from) {
    return std::unexpected(std::move(from.error()));
  }
  auto to = pointOf(entries.to, TIME_SIDE_TO, i_entries.from.day, i_days);
  if (!to) {
    return std::unexpected(std::move(to.error()));
  }
  choice.limits = {*from, *to};
  if (isLater(choice, i_days)) {
    return std::unexpected(TimeProblem{TIME_SIDE_TO, "From is later than To"});
  }
  return choice;
}

bool TimeText::isBlank(const std::string_view i_text) {
  return trimmed(i_text).empty();
}

std::optional<TimeEntry> TimeText::readStamp(const std::string_view i_text) {
  const std::string_view text = trimmed(i_text);
  const size_t space = text.find(' ');
  if (space == std::string_view::npos) {
    return std::nullopt;
  }
  const std::string_view day = text.substr(0U, space);
  const std::string_view clock = text.substr(space + 1U);
  // Nothing but digits comes after the milliseconds.
  const std::string_view more =
      clock.substr(std::min(CLOCK_SIZE, clock.size()));
  const std::string_view kept = clock.substr(0U, CLOCK_SIZE);
  if (more.find_first_not_of("0123456789") != std::string_view::npos ||
      !TimePoints::read({day, clock}) || !msOf(kept, TIME_SIDE_FROM)) {
    return std::nullopt;
  }
  return TimeEntry{std::string(day), std::string(kept)};
}

TimeEntries TimeText::entries(const TimeLimits& i_limits) {
  TimeEntries entries;
  if (i_limits.from) {
    entries.from = entryOf(*i_limits.from, TIME_SIDE_FROM);
  }
  if (i_limits.to) {
    entries.to = entryOf(*i_limits.to, TIME_SIDE_TO);
  }
  return entries;
}

std::string TimeText::label(const TimeLimits& i_limits) {
  const auto cut = [](const TimePoint& i_point, const size_t i_size) {
    return clockOf(i_point).substr(0U, i_size);
  };
  const std::optional<TimePoint>& from = i_limits.from;
  const std::optional<TimePoint>& to = i_limits.to;
  if (!from && !to) {
    return {};
  }
  if (!to) {
    return std::format(
        "from {}", isDayStart(*from) ? dayOf(*from) : cut(*from, MINUTE_SIZE));
  }
  if (!from) {
    return std::format("to {}",
                       isDayEnd(*to) ? dayOf(*to) : cut(*to, MINUTE_SIZE));
  }
  if (!isSameDay(*from, *to)) {
    return std::format("{}\u2013{}", dayOf(*from), dayOf(*to));
  }
  if (isDayStart(*from) && isDayEnd(*to)) {
    return dayOf(*from);
  }
  size_t size = MINUTE_SIZE;
  if (from->ms / MINUTE == to->ms / MINUTE) {
    if (from->ms % MINUTE == 0 && to->ms % MINUTE == MINUTE - 1) {
      return cut(*from, MINUTE_SIZE);
    }
    size = SECOND_SIZE;
  }
  return std::format("{}\u2013{}", cut(*from, size), cut(*to, size));
}

std::string TimeText::full(const TimeLimits& i_limits) {
  std::string text;
  if (i_limits.from) {
    text = std::format("From {}", write(*i_limits.from));
  }
  if (i_limits.to) {
    text += std::format("{} {}", text.empty() ? "Up to" : " to",
                        write(*i_limits.to));
  }
  return text;
}

std::string TimeText::write(const TimePoint& i_point) {
  const std::string text =
      std::format("{} {}", dayOf(i_point), clockOf(i_point));
  return i_point.year == 0U ? text
                            : std::format("{:04}-{}", i_point.year, text);
}

std::optional<TimePoint> TimeText::parse(const std::string_view i_text) {
  const size_t space = i_text.find(' ');
  if (space == std::string_view::npos) {
    return std::nullopt;
  }
  return TimePoints::read(
      {i_text.substr(0U, space), i_text.substr(space + 1U)});
}

}  // namespace iv::logcat
