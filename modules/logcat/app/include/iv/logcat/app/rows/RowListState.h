#pragma once

#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

#include "iv/logcat/engine/LineId.h"
#include "iv/logcat/engine/Row.h"
#include "iv/ui/TableTypes.h"

namespace iv::logcat {

// A fetch sent and not answered yet.
struct PendingFetch {
  uint64_t ticket = 0U;
  ui::RowRange rows;  // what was asked for
};

// The list shows what it has.
struct RowsShowing {};
// The rows are being read again, and the list waits to hear where a line has
// got to. Until then it goes on showing the old ones.
struct RowsSeeking {
  LineId line;
  uint64_t ticket = 0U;    // that of the fetch of the line
  uint64_t rowCount = 0U;  // of the new rows, so far
};
using RowsPhase = std::variant<RowsShowing, RowsSeeking>;

// A list of rows seen through a table: how far it has got, where the user is in
// it, and the few rows held to draw. The log and the search results are two.
struct RowListState {
  uint64_t rowCount = 0U;  // all rows there are, held or not
  ui::ScrollState scroll;
  std::optional<ui::TableSelection> selection;
  ui::RowRange visible;     // the rows in view, as the table last said
  uint64_t firstHeld = 0U;  // row number of held[0]
  std::vector<Row> held;
  std::optional<PendingFetch> pending;  // the newest fetch sent
  uint64_t lastTicket = 0U;             // never goes back, so none is reused
  // The line last seen at the top, which a reload looks for.
  std::optional<LineId> topLine;
  RowsPhase phase;
};

}  // namespace iv::logcat
