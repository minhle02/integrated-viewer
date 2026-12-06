#include "iv/logcat/app/rows/RowList.h"

namespace iv::logcat {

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

}  // namespace iv::logcat
