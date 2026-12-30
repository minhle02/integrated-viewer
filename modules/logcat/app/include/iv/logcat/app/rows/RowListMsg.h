#pragma once

#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

#include "iv/logcat/api/LineId.h"
#include "iv/logcat/api/Row.h"
#include "iv/logcat/app/copy/CopyAs.h"
#include "iv/logcat/core/Filter.h"
#include "iv/ui/TableTypes.h"

namespace iv::logcat {

// From the table: where the user is, after something changed.
struct RowsReported {
  ui::ScrollState scroll;
  ui::RowRange visible;
  std::optional<ui::TableSelection> selection;
  // How many rows would be in view if each had one line of text. 0 from a table
  // whose rows all have: as many as there are in view.
  uint64_t fits = 0U;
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
  // One per row. A row without any is marked by no filter.
  std::vector<std::vector<FilterId>> marks = {};
};
// The filters that match the rows held have changed: these are the new marks of
// those rows, one per row.
struct RowsMarked {
  std::vector<std::vector<FilterId>> marks;
};
// New filters: the engine builds the log again from the same lines.
struct RowsReload {};
// Go to this line, or to the next one there is.
struct RowsReveal {
  LineId line;
};
// The user copies these rows, which are the selected ones: runs in row order,
// as TableSelect::ranges gives them.
struct RowsCopyPressed {
  std::vector<ui::RowRange> rows;
  CopyAs as = {};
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
                 RowsCopyPressed, RowsClear, RowsFollow, RowsMarked>;

}  // namespace iv::logcat
