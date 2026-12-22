#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <variant>
#include <vector>

#include "iv/logcat/api/Request.h"
#include "iv/logcat/api/Row.h"
#include "iv/logcat/app/copy/CopyAs.h"

namespace iv::logcat {

// The user copies rows of a panel. It replaces a copy still being collected.
struct CopyStarted {
  Panel from = PANEL_LOG;
  std::map<uint64_t, Row> rows = {};  // by row number: those at hand
  std::vector<RowSpan> missing = {};  // the others, in row order
  bool cut = false;
  CopyAs as = {};
  // The names of the files by LineId::segment, for a copy of file names.
  std::vector<std::string> files = {};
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
