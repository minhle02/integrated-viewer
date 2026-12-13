#include "iv/logcat/app/rows/RowList.h"

#include <cmath>

namespace iv::logcat {
namespace {

// Less than this, in rows, is rounding and not the view moving.
constexpr double STILL = 0.0001;

}  // namespace

const Row* RowList::at(const RowListState& i_state, const uint64_t i_row) {
  if (i_row < i_state.firstHeld ||
      i_row - i_state.firstHeld >= i_state.held.size()) {
    return nullptr;
  }
  return &i_state.held[static_cast<size_t>(i_row - i_state.firstHeld)];
}

std::span<const FilterId> RowList::marksAt(const RowListState& i_state,
                                           const uint64_t i_row) {
  // A row held without marks, as when none were given, has none.
  if (i_row < i_state.firstHeld ||
      i_row - i_state.firstHeld >= i_state.marks.size()) {
    return {};
  }
  return i_state.marks[static_cast<size_t>(i_row - i_state.firstHeld)];
}

std::optional<RowsReported> RowList::news(const RowListState& i_state,
                                          const RowsReported& i_now) {
  const ui::ScrollState& now = i_now.scroll;
  const ui::ScrollState& then = i_state.scroll;
  if (i_state.jumpTo || now.following != then.following ||
      now.position.row != then.position.row ||
      std::abs(now.position.offset - then.position.offset) > STILL ||
      i_now.visible.first != i_state.visible.first ||
      i_now.visible.count != i_state.visible.count ||
      i_now.selection.has_value() != i_state.selection.has_value() ||
      (i_now.selection &&
       (i_now.selection->anchor != i_state.selection->anchor ||
        i_now.selection->cursor != i_state.selection->cursor))) {
    return i_now;
  }
  return std::nullopt;
}

}  // namespace iv::logcat
