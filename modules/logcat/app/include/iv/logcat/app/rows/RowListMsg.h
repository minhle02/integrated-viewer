#pragma once

#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

#include "iv/logcat/engine/LineId.h"
#include "iv/logcat/engine/Row.h"
#include "iv/ui/TableTypes.h"

namespace iv::logcat {

// From the table: where the user is, after something changed.
struct RowsReported {
  ui::ScrollState scroll;
  ui::RowRange visible;
  std::optional<ui::TableSelection> selection;
};
// There are this many rows now.
struct RowsCounted {
  uint64_t rowCount = 0U;
};
// The answer to a fetch.
struct RowsArrived {
  uint64_t ticket = 0U;
  uint64_t firstRow = 0U;
  uint64_t rowCount = 0U;  // all rows there were
  std::vector<Row> rows;
  std::optional<uint64_t> anchorRow = std::nullopt;  // of a line asked for
};
// New filters: the same files are being read again.
struct RowsReload {};
// Go to this line, or to the next one there is.
struct RowsReveal {
  LineId line;
};
// The user copies these rows, which are the selected ones.
struct RowsCopyPressed {
  ui::RowRange rows;
};
// These rows are gone: other files, or none.
struct RowsClear {};
// Follow the newest row, or stay where the view is, as the user asks with a
// button.
struct RowsFollow {
  bool following = false;
};

using RowListMsg =
    std::variant<RowsReported, RowsCounted, RowsArrived, RowsReload, RowsReveal,
                 RowsCopyPressed, RowsClear, RowsFollow>;

}  // namespace iv::logcat
