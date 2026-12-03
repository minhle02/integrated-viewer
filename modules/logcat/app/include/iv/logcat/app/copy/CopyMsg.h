#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <variant>
#include <vector>

#include "iv/logcat/engine/Request.h"
#include "iv/logcat/engine/Row.h"

namespace iv::logcat {

// The user copies rows of a list. It replaces a copy still being collected.
struct CopyStarted {
  CopySource from = COPY_SOURCE_LOG;
  std::map<uint64_t, std::string> lines;  // by row: those at hand
  std::vector<RowSpan> missing;           // the others, in row order
  bool cut = false;
};
// The answer to the fetch of the missing rows.
struct CopyArrived {
  uint64_t ticket = 0U;
  std::vector<Row> rows;
};
// A list is gone, with what was being copied from it.
struct CopyDropped {
  CopySource from = COPY_SOURCE_LOG;
};

using CopyMsg = std::variant<CopyStarted, CopyArrived, CopyDropped>;

}  // namespace iv::logcat
