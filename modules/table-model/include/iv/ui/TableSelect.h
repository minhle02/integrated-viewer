#pragma once

#include <cstdint>
#include <optional>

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
  // A click on a row. With i_extend (Shift) the selection runs from where it
  // started to this row. Otherwise it is this row alone.
  static TableSelection click(const std::optional<TableSelection>& i_selection,
                              const uint64_t i_row, const bool i_extend);

  // Up or down by a row, staying within i_extent. With nothing selected, or no
  // rows, there is nothing to move.
  static std::optional<TableSelection> step(
      const std::optional<TableSelection>& i_selection, const SelectStep i_step,
      const bool i_extend, const TableExtent& i_extent);

  // The selected rows, from the first to the last.
  static RowRange rows(const TableSelection& i_selection);

  static bool contains(const TableSelection& i_selection, const uint64_t i_row);

  // The selection brought within the rows there are, or nothing if none are.
  static std::optional<TableSelection> clamp(
      const std::optional<TableSelection>& i_selection,
      const TableExtent& i_extent);
};

}  // namespace iv::ui
