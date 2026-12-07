#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <variant>
#include <vector>

#include "iv/logcat/api/Request.h"
#include "iv/logcat/api/Row.h"

namespace iv::logcat {

// The user copies rows of a panel. It replaces a copy still being collected.
struct CopyStarted {
  Panel from = PANEL_LOG;
  std::map<uint64_t, std::string> lines;  // by row: those at hand
  std::vector<RowSpan> missing;           // the others, in row order
  bool cut = false;
};
// The answer to the fetch of the missing rows.
struct CopyArrived {
  uint64_t ticket = 0U;
  std::vector<Row> rows;
};
// A panel's rows are gone, with what was being copied from them.
struct CopyDropped {
  Panel from = PANEL_LOG;
};

using CopyMsg = std::variant<CopyStarted, CopyArrived, CopyDropped>;

}  // namespace iv::logcat
