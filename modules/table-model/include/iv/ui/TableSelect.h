#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "iv/ui/TableTypes.h"

namespace iv::ui {

// A step of the selection with the arrow keys.
enum SelectStep : uint8_t {
  SELECT_STEP_UP = 0,
  SELECT_STEP_DOWN,
  SELECT_STEP_MAX,
};

// What clicking and the arrow keys do to the selection. Nothing is kept between
// calls.
class TableSelect {
 public:
  // A click on a row. With i_extend (Shift) the run being made goes from its
  // anchor to this row, and the kept runs stay. Otherwise it is this row alone.
  static TableSelection click(const std::optional<TableSelection>& i_selection,
                              const uint64_t i_row, const bool i_extend);

  // A Ctrl-click (⌘-click on macOS) on a row: the rows selected stay, and the
  // row is added, or taken out if it was selected. With i_extend (Shift too),
  // the rows from the anchor to this row are added. Nothing is left if the
  // only selected row is taken out.
  static std::optional<TableSelection> toggle(
      const std::optional<TableSelection>& i_selection, const uint64_t i_row,
      const bool i_extend);

  // A drag to a row from the one pressed: the run being made ends there. A
  // drag from a row that Ctrl-click took out selects nothing.
  static std::optional<TableSelection> dragTo(
      const std::optional<TableSelection>& i_selection, const uint64_t i_row);

  // Up or down by a row, staying within i_extent. With i_extend the run being
  // made grows or shrinks, and the kept runs stay; otherwise one row is left.
  // With nothing selected, or no rows, there is nothing to move.
  static std::optional<TableSelection> step(
      const std::optional<TableSelection>& i_selection, const SelectStep i_step,
      const bool i_extend, const TableExtent& i_extent);

  // The run being made, from its first row to its last, selected or not.
  static RowRange run(const TableSelection& i_selection);

  // All the selected rows, as runs in row order, apart from each other.
  static std::vector<RowRange> ranges(const TableSelection& i_selection);

  // How many rows are selected.
  static uint64_t count(const TableSelection& i_selection);

  static bool contains(const TableSelection& i_selection, const uint64_t i_row);

  // The selection brought within the rows there are, or nothing if none are.
  static std::optional<TableSelection> clamp(
      const std::optional<TableSelection>& i_selection,
      const TableExtent& i_extent);
};

}  // namespace iv::ui
