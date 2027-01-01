#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "iv/logcat/api/Row.h"
#include "iv/logcat/app/bookmarks/BookmarksState.h"
#include "iv/logcat/app/filters/FiltersState.h"
#include "iv/logcat/app/rows/Highlighter.h"
#include "iv/logcat/app/rows/LogColumn.h"
#include "iv/logcat/app/rows/RowListMsg.h"
#include "iv/logcat/app/rows/RowListState.h"
#include "iv/logcat/app/time/TimeMsg.h"
#include "iv/logcat/ui/LogPainter.h"
#include "iv/ui/Look.h"
#include "iv/ui/VirtualTable.h"

namespace iv::logcat {

// What a table of rows keeps from frame to frame. It is not app state.
struct RowTableMemory {
  ui::TableMemory table;
  // The width of each column shown, once drawn.
  std::vector<float> widths;
  // A right-click in the last frame: the menu comes up in this one, when the
  // list knows what is selected.
  bool menuAsked = false;
  Highlighter highlighter;
};

struct RowTableSpec {
  const char* id = "rows";
  std::span<const LogColumn> columns;
  HighlightPatterns highlight;
  // What is bookmarked already, for the right-click menu.
  const BookmarksState& bookmarks;
  // Whether the right-click menu offers a bookmark and the time filter. Without
  // it, copies only.
  bool offersLineActions = true;
  // Who paints the rows, or null, and which panel this table is.
  LogPainter* painter = nullptr;
  PaintPanel panel = PAINT_PANEL_LOG;
  // The most lines of text that a message takes.
  uint32_t maxLines = 1U;
  // Whether lines separate the rows and the columns.
  bool borders = false;
};

// What the user did, for the view to send on.
struct RowTableResult {
  // Where the user is now, if that is news to the list.
  std::optional<RowsReported> report;
  std::optional<RowsCopyPressed> copy;  // by the keys, or by the menu
  std::optional<uint64_t> pressed;
  std::optional<Row> bookmark;         // a line to bookmark
  std::optional<TimeLinePicked> time;  // a limit for the time filter
  // It is scrolling by itself, and needs another frame.
  bool animating = false;
};

// A list of rows drawn as a table: the log, and the search results.
class RowTable {
 public:
  static RowTableResult draw(const RowTableSpec& i_spec,
                             const RowListState& i_list,
                             const std::vector<FilterItem>& i_filters,
                             const ui::Look& i_look, RowTableMemory& o_memory);
};

}  // namespace iv::logcat
