#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "iv/logcat/engine/Row.h"
#include "iv/ui/TableTypes.h"

namespace iv::logcat {

// A fetch sent and not answered yet.
struct PendingFetch {
  uint64_t ticket = 0U;
  ui::RowRange rows;  // what was asked for
};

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
};

}  // namespace iv::logcat
