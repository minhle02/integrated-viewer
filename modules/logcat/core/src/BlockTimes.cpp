#include "iv/logcat/core/BlockTimes.h"

#include <algorithm>
#include <optional>

namespace iv::logcat {

BlockTimes BlockTimes::of(const std::span<const LogLine> i_lines) {
  BlockTimes times;
  size_t last = 0U;  // the day of the line before, which is most often the same
  for (const LogLine& line : i_lines) {
    const std::optional<TimePoint> point =
        TimePoints::read({line.date, line.clockTime});
    if (!point) {
      times.hasOther = true;  // no limits let it through
      continue;
    }
    if (last >= times.days.size() || times.days[last].day != line.date) {
      const auto found =
          std::ranges::find(times.days, line.date, &DayTimes::day);
      last = static_cast<size_t>(found - times.days.begin());
      if (found == times.days.end()) {
        times.days.push_back(
            DayTimes{std::string(line.date), point->ms, point->ms});
      }
    }
    DayTimes& day = times.days[last];
    day.earliestMs = std::min(day.earliestMs, point->ms);
    day.latestMs = std::max(day.latestMs, point->ms);
  }
  return times;
}

TimeReach BlockTimes::reach(const TimeLimits& i_limits) const {
  if (!known) {
    return TIME_REACH_SOME;
  }
  bool some = false;
  bool all = !hasOther;
  for (const DayTimes& each : days) {
    std::optional<TimePoint> first = TimePoints::readDay(each.day);
    if (!first) {
      return TIME_REACH_SOME;
    }
    const TimeLimits limits = i_limits.comparedWith(first->year);
    const bool overYear = limits.isOverYear();
    TimePoint last = *first;
    first->ms = each.earliestMs;
    last.ms = each.latestMs;
    const bool endsAfterFrom =
        !limits.from || !TimePoints::isBefore(last, *limits.from);
    const bool startsBeforeTo =
        !limits.to || !TimePoints::isBefore(*limits.to, *first);
    const bool startsAfterFrom =
        !limits.from || !TimePoints::isBefore(*first, *limits.from);
    const bool endsBeforeTo =
        !limits.to || !TimePoints::isBefore(*limits.to, last);
    some = some || (overYear ? endsAfterFrom || startsBeforeTo
                             : endsAfterFrom && startsBeforeTo);
    // Over the end of a year, both ends may pass with a gap between them.
    all = all && (overYear ? startsAfterFrom || endsBeforeTo
                           : limits.contains(*first) && limits.contains(last));
  }
  if (!some) {
    return TIME_REACH_NONE;
  }
  return all ? TIME_REACH_ALL : TIME_REACH_SOME;
}

}  // namespace iv::logcat
