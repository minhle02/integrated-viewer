#pragma once

// What a table's scrolling and selection are made of. Rows are numbered from 0,
// with 64 bits, since there are more than a float can tell apart.

#include <cstdint>
#include <vector>

namespace iv::ui {

// Where the view's top edge is.
struct ScrollPosition {
  uint64_t row = 0U;
  // How much of that row is above the edge, from 0 up to but not 1.
  double offset = 0.0;
};

struct ScrollState {
  ScrollPosition position;
  // Whether the view stays at the last row as rows are added.
  bool following = false;
};

// How much there is to show, and how much of it fits.
struct TableExtent {
  uint64_t rowCount = 0U;
  // The view's height in rows, which need not be whole.
  double visibleRows = 0.0;
};

struct RowRange {
  uint64_t first = 0U;
  uint64_t count = 0U;

  bool operator==(const RowRange&) const = default;
};

// The track a scrollbar's thumb moves in, in logical units.
struct ScrollTrack {
  double length = 0.0;
  // The thumb is never shorter, so that it can still be grabbed.
  double minimumThumb = 0.0;
};

// The thumb, from the start of its track.
struct ScrollThumb {
  double top = 0.0;
  double height = 0.0;
};

// The selected rows: the run being made, from the anchor to the cursor, and the
// runs that Ctrl-click (⌘-click on macOS) kept from before it. TableSelect
// makes and reads it.
struct TableSelection {
  // Where the run being made started, which extending it keeps.
  uint64_t anchor = 0U;
  // The row chosen last, which may be before or after the anchor.
  uint64_t cursor = 0U;
  // The runs kept from before: in row order, apart from each other. The run
  // being made may overlap them.
  std::vector<RowRange> kept = {};
  // Whether the run being made is selected. Not when Ctrl-click took the row
  // out: the anchor and the cursor stay there, for Shift-click to go on from.
  bool running = true;

  bool operator==(const TableSelection&) const = default;
};

// A column given a new width by dragging its edge in the header.
struct ColumnResize {
  uint32_t column = 0U;
  float width = 0.0F;
};

}  // namespace iv::ui
