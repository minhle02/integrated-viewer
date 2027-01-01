#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/logcat/api/RequestError.h"
#include "iv/logcat/app/time/TimeEntry.h"
#include "iv/logcat/app/time/TimeState.h"

namespace iv::logcat {

// The panel came up. What was entered before and not applied is still there.
struct TimePanelOpened {};
// The panel wants to know the days again, as the log has grown.
struct TimeDaysAsked {};
// A day of the list, or none: the limit is then gone. It applies at once.
struct TimeDayPicked {
  TimeSide side = TIME_SIDE_FROM;
  std::string day;
};
struct TimeClockEdited {
  TimeSide side = TIME_SIDE_FROM;
  std::string clock;
};
// A timestamp was pasted into the field of a time. It fills the day too, and
// applies as a typed time does.
struct TimeStampPasted {
  TimeSide side = TIME_SIDE_FROM;
  TimeEntry entry;
};
// Enter, or the Apply button.
struct TimeApplyPressed {};
// The time of a line, to start or end at. It applies at once.
struct TimeLinePicked {
  TimeSide side = TIME_SIDE_FROM;
  std::string day;
  std::string clock;
};
// The times of two lines, to show what is between them. It applies at once.
struct TimeRangePicked {
  TimeEntry from;
  TimeEntry to;
};
struct TimeClearPressed {};
// Back to what is applied, without what was entered since.
struct TimeRevertPressed {};
// Limits for the next load of the log of another window.
struct TimeCarried {
  CarriedTime carried;
};

// The engine told the days, or said that it does not know such a request.
struct TimeDaysListed {
  uint64_t ticket = 0U;
  std::vector<std::string> days;
};
struct TimeDaysRefused {};
// The engine's answer to the limits: no error if it took them.
struct TimeReplied {
  std::optional<RequestError> error;
};
// A new load: the engine has dropped the limits.
struct TimeReset {};
// The load that the carried limits are for has been asked of the engine, or
// another one has.
struct TimeCarriedLoaded {};
struct TimeCarriedDropped {};

using TimeMsg =
    std::variant<TimePanelOpened, TimeDaysAsked, TimeDayPicked, TimeClockEdited,
                 TimeStampPasted, TimeApplyPressed, TimeLinePicked,
                 TimeRangePicked, TimeClearPressed, TimeRevertPressed,
                 TimeCarried, TimeDaysListed, TimeDaysRefused, TimeReplied,
                 TimeReset, TimeCarriedLoaded, TimeCarriedDropped>;

}  // namespace iv::logcat
