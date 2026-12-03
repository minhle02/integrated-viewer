#include "iv/logcat/app/rows/RowList.h"

namespace iv::logcat {

const Row* RowList::at(const RowListState& i_state, const uint64_t i_row) {
  if (i_row < i_state.firstHeld ||
      i_row - i_state.firstHeld >= i_state.held.size()) {
    return nullptr;
  }
  return &i_state.held[static_cast<size_t>(i_row - i_state.firstHeld)];
}

}  // namespace iv::logcat
