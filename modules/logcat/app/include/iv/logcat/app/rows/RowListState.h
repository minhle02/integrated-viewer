#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <variant>
#include <vector>

#include "iv/logcat/api/LineId.h"
#include "iv/logcat/api/Row.h"
#include "iv/logcat/core/Filter.h"
#include "iv/ui/TableTypes.h"

namespace iv::logcat {

// A fetch sent and not answered yet.
struct PendingFetch {
  uint64_t ticket = 0U;
  ui::RowRange rows;  // what was asked for
};

// The list shows what it has.
struct RowsShowing {};
enum SeekPurpose : uint8_t {
  SEEK_PURPOSE_KEEP_PLACE = 0,  // after new filters, to stay at a line
  SEEK_PURPOSE_REVEAL,          // to go to a line, such as a search result
  SEEK_PURPOSE_MAX,
};
// The list waits to hear which row a line is. Meanwhile it asks for nothing
// else, which would take the place of that fetch.
struct RowsSeeking {
  LineId line;
  SeekPurpose purpose = SEEK_PURPOSE_KEEP_PLACE;
  uint64_t ticket = 0U;    // that of the fetch of the line
  uint64_t rowCount = 0U;  // the newest count heard
  // The rows are being read again. None are held, and the count is the old one.
  bool stale = false;
};
using RowsPhase = std::variant<RowsShowing, RowsSeeking>;

// A list of rows seen through a table: how far it has got, where the user is in
// it, and the few rows held to draw. The log and the search results are two.
struct RowListState {
  uint64_t rowCount = 0U;  // all rows there are, held or not
  // A higher count heard while following. rowCount takes it once the rows at
  // that end are here, so that the table is never moved to rows it cannot draw.
  std::optional<uint64_t> ahead;
  ui::ScrollState scroll;
  std::optional<ui::TableSelection> selection;
  // The selected rows seen so far, by row number. See SelectedLines.
  std::map<uint64_t, Row> picked;
  std::optional<uint64_t> jumpTo;  // a row for the table to bring into view
  ui::RowRange visible;            // the rows in view, as the table last said
  uint64_t fits = 0U;              // the most rows in view, as it said too
  uint64_t firstHeld = 0U;         // row number of held[0]
  std::vector<Row> held;
  // The ids of the filters that match each held row, by index, as RowMarks
  // finds them.
  std::vector<std::vector<FilterId>> marks;
  std::optional<PendingFetch> pending;  // the newest fetch sent
  uint64_t lastTicket = 0U;             // never goes back, so none is reused
  // The line last seen at the top, which a reload looks for.
  std::optional<LineId> topLine;
  RowsPhase phase;
};

}  // namespace iv::logcat
