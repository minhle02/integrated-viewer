#pragma once

#include <cstdint>
#include <variant>

// What a list of rows asks of its parent.

namespace iv::logcat {

// Fetch these rows, and send RowsArrived with the same ticket.
struct RowsWanted {
  uint64_t first = 0U;
  uint32_t count = 0U;
  uint64_t ticket = 0U;
};

using RowListOut = std::variant<RowsWanted>;

}  // namespace iv::logcat
