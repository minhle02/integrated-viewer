#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <variant>
#include <vector>

#include "iv/logcat/engine/LineId.h"
#include "iv/logcat/engine/Request.h"

// What a list of rows asks of its parent.

namespace iv::logcat {

// Fetch these rows, and send RowsArrived with the same ticket.
struct RowsWanted {
  std::variant<uint64_t, LineId> start;  // a row number, or a line
  uint32_t count = 0U;
  uint64_t ticket = 0U;
};

// Copy rows: what is at hand of them, and what has to be read.
struct RowsCopy {
  std::map<uint64_t, std::string> lines;  // by row
  std::vector<RowSpan> missing;           // in row order
  bool cut = false;  // more were selected than one copy takes
};

using RowListOut = std::variant<RowsWanted, RowsCopy>;

}  // namespace iv::logcat
