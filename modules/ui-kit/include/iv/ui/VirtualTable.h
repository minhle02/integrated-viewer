#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "iv/ui/Look.h"
#include "iv/ui/TableSource.h"
#include "iv/ui/TableTypes.h"
#include "iv/ui/TableWheel.h"

namespace iv::ui {

// A drag of the scrollbar's thumb.
struct TableDrag {
  // How far below the thumb's top it was grabbed.
  double grab = 0.0;
  // The rows there were then, and the end of them. The scrollbar keeps to both
  // until let go.
  TableExtent extent;
  ScrollPosition end;
};

// A row that a jump brought into view while rows above it were still to arrive.
// They can be tall and push it out of view, so it is put in its place again
// until they are here.
struct TableHold {
  uint64_t row = 0U;
  // Where it was put last. The hold is over once the view is elsewhere.
  ScrollPosition position;
};

// A drag of a column's edge.
struct ColumnDrag {
  uint32_t column = 0U;
  // The width and the mouse's position when it began.
  float width = 0.0F;
  float mouse = 0.0F;
};

// What the widget remembers from frame to frame. The caller keeps it, one for
// each table. It is not app state.
struct TableMemory {
  std::optional<TableDrag> drag;
  std::optional<ColumnDrag> columnDrag;
  std::optional<TableHold> hold;
  // Whether the button now held was pressed on a row, so that dragging selects.
  bool pressedRow = false;
  WheelState wheel;
};

struct TableSpec {
  // Names the table among its neighbours, as Dear ImGui's widgets need.
  const char* id = "table";
  std::span<const TableColumn> columns;
  ScrollState scroll;
  std::optional<TableSelection> selection;
  // A row to bring into view, given for one frame (TableScroll::jump).
  std::optional<uint64_t> jumpTo;
  // The most lines of text that a column that wraps gives a row.
  uint32_t maxLines = 1U;
  // Whether lines separate the rows and the columns. They take no room.
  bool borders = false;
};

struct TableResult {
  ScrollState scroll;
  // The rows drawn, which are those to have ready.
  RowRange visible;
  // How many rows would be in view if each had one line of text.
  uint64_t fits = 0U;
  std::optional<TableSelection> selection;
  // A row clicked in this frame without Shift or Ctrl (⌘ on macOS), also one
  // that was selected already.
  std::optional<uint64_t> pressed;
  // Rows the user asked to copy, as TableSelect::ranges gives them. The caller
  // does the copying, since they need not be rows the table has seen.
  std::optional<std::vector<RowRange>> copy;
  // A right-click asked for a menu about the selection. A row that was not in
  // it is now selected alone.
  bool menu = false;
  // A column the user is giving a new width, for the caller to keep.
  std::optional<ColumnResize> resize;
  // The table is scrolling by itself, so it needs another frame although no
  // input may come.
  bool animating = false;
};

// A table that holds no rows and asks only for those in view, so that its cost
// does not grow with their number. It scrolls by itself, with 64-bit rows,
// because Dear ImGui's float positions cannot tell the rows of a large log
// apart.
//
// A row is as tall as the text of its column that wraps. The table measures the
// rows in view and those up to a view away, in each frame, and no others.
class VirtualTable {
 public:
  // Draws into the space left in the current window.
  //
  // Wheel and trackpad scroll it under the mouse. A click selects a row,
  // Shift-click or dragging a range, and a right-click asks for a menu;
  // dragging above or below the rows scrolls them, faster the farther out. Once
  // clicked it takes the keys: arrows move the selection (Shift extends), or
  // scroll when nothing is selected; Page, Home and End scroll; ⌘↑ and ⌘↓ go to
  // the ends, and ⌘C asks to copy.
  static TableResult draw(const TableSpec& i_spec, const TableSource& i_source,
                          const Look& i_look, TableMemory& o_memory);
};

}  // namespace iv::ui
