#pragma once

#include <cstdint>
#include <optional>

#include "iv/logcat/api/Row.h"
#include "iv/logcat/app/rows/RowListState.h"

namespace iv::logcat {

// The line shown whole, beside the log.
struct LogDetail {
  uint64_t row = 0U;
  Row line;  // a copy, which stays while the log scrolls elsewhere
};

// The log is being built again, as the engine checks the lines against new
// layers.
struct LogBuilding {
  uint64_t linesChecked = 0U;
  uint64_t linesToCheck = 0U;
};

struct LogState {
  RowListState rows;
  std::optional<LogDetail> detail;  // of the row selected last
  // Set from the moment new filters are taken, until the engine has the log
  // shown as they say.
  std::optional<LogBuilding> building;
};

}  // namespace iv::logcat
