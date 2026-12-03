#pragma once

#include <cstdint>
#include <optional>

#include "iv/logcat/app/rows/RowListState.h"
#include "iv/logcat/engine/Row.h"

namespace iv::logcat {

// The line shown whole, beside the log.
struct LogDetail {
  uint64_t row = 0U;
  Row line;  // a copy, which stays while the log scrolls elsewhere
};

struct LogState {
  RowListState rows;
  std::optional<LogDetail> detail;  // of the row selected last
};

}  // namespace iv::logcat
