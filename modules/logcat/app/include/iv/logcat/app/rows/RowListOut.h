#pragma once

#include <cstdint>
#include <variant>

#include "iv/logcat/engine/LineId.h"

// What a list of rows asks of its parent.

namespace iv::logcat {

// Fetch these rows, and send RowsArrived with the same ticket.
struct RowsWanted {
  std::variant<uint64_t, LineId> start;  // a row number, or a line
  uint32_t count = 0U;
  uint64_t ticket = 0U;
};

using RowListOut = std::variant<RowsWanted>;

}  // namespace iv::logcat
