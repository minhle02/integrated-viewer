#include "iv/ui/TableSelect.h"

#include <algorithm>

namespace iv::ui {

TableSelection TableSelect::click(
    const std::optional<TableSelection>& i_selection, const uint64_t i_row,
    const bool i_extend) {
  const uint64_t anchor = i_extend && i_selection ? i_selection->anchor : i_row;
  return {anchor, i_row};
}

std::optional<TableSelection> TableSelect::step(
    const std::optional<TableSelection>& i_selection, const SelectStep i_step,
    const bool i_extend, const TableExtent& i_extent) {
  const auto selection = clamp(i_selection, i_extent);
  if (!selection) {
    return std::nullopt;
  }
  uint64_t cursor = selection->cursor;
  if (i_step == SELECT_STEP_UP && cursor > 0U) {
    --cursor;
  } else if (i_step == SELECT_STEP_DOWN && cursor + 1U < i_extent.rowCount) {
    ++cursor;
  }
  return click(selection, cursor, i_extend);
}

RowRange TableSelect::rows(const TableSelection& i_selection) {
  const auto [first, last] =
      std::minmax({i_selection.anchor, i_selection.cursor});
  return {first, last - first + 1U};
}

bool TableSelect::contains(const TableSelection& i_selection,
                           const uint64_t i_row) {
  const RowRange range = rows(i_selection);
  return i_row >= range.first && i_row - range.first < range.count;
}

std::optional<TableSelection> TableSelect::clamp(
    const std::optional<TableSelection>& i_selection,
    const TableExtent& i_extent) {
  if (!i_selection || i_extent.rowCount == 0U) {
    return std::nullopt;
  }
  const uint64_t last = i_extent.rowCount - 1U;
  return TableSelection{std::min(i_selection->anchor, last),
                        std::min(i_selection->cursor, last)};
}

}  // namespace iv::ui
