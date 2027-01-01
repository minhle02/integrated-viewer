#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "iv/logcat/app/time/TimeEntry.h"
#include "iv/logcat/core/TimeLimits.h"
#include "iv/ports/FileRef.h"

namespace iv::logcat {

// The limits that another window gave, for the load that shows its log.
struct CarriedTime {
  TimeLimits limits;
  ports::FileRef capture;  // the file, if it is opened as one
};

struct TimeState {
  // In the panel. It stays while the panel is closed, until it is applied.
  TimeEntries entered;
  // What the engine took: the limits, and the entries they were read from.
  TimeChoice applied;
  std::vector<std::string> days;  // of the log, as last told
  // Entries to apply once the engine has told the days.
  std::optional<TimeEntries> pending;
  // Waiting to hear whether the engine takes it.
  std::optional<TimeChoice> sent;
  uint64_t ticket = 0U;  // of the days asked for last
  bool isAsking = false;
  std::optional<TimeProblem> problem;  // why the last entries are not applied
  std::optional<CarriedTime> carried;
  // The engine knows no time filter. It stays so for as long as the app runs.
  bool isTooOld = false;
};

}  // namespace iv::logcat
