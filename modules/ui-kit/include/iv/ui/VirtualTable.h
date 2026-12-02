#pragma once

#include <optional>
#include <span>

#include "iv/ui/Look.h"
#include "iv/ui/TableSource.h"
#include "iv/ui/TableTypes.h"
#include "iv/ui/TableWheel.h"

namespace iv::ui {

// A drag of the scrollbar's thumb.
struct TableDrag {
  // How far below the thumb's top it was grabbed.
  double grab = 0.0;
  // The rows there were then. The scrollbar keeps to them until let go.
  TableExtent extent;
};

// What the widget remembers from frame to frame. The caller keeps it, one for
// each table. It is not app state.
struct TableMemory {
  std::optional<TableDrag> drag;
  WheelState wheel;
};

struct TableSpec {
  // Names the table among its neighbours, as Dear ImGui's widgets need.
  const char* id = "table";
  std::span<const TableColumn> columns;
  ScrollState scroll;
};

struct TableResult {
  ScrollState scroll;
  // The rows drawn, which are those to have ready.
  RowRange visible;
};

// A table that holds no rows and asks only for those in view, so that its cost
// does not grow with their number. It scrolls by itself, with 64-bit rows,
// because Dear ImGui's float positions cannot tell the rows of a large log
// apart.
class VirtualTable {
 public:
  // Draws into the space left in the current window. Wheel and trackpad scroll
  // it under the mouse; once clicked it also takes the arrow, Page, Home and
  // End keys.
  static TableResult draw(const TableSpec& i_spec, const TableSource& i_source,
                          const Look& i_look, TableMemory& o_memory);
};

}  // namespace iv::ui
