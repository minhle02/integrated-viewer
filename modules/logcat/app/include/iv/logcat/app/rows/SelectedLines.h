#pragma once

#include <cstdint>
#include <span>

#include "iv/logcat/api/Row.h"
#include "iv/logcat/app/rows/RowListOut.h"
#include "iv/logcat/app/rows/RowListState.h"
#include "iv/ui/TableTypes.h"

namespace iv::logcat {

// The selected rows, kept as the selection grows, so that copying reads from
// the files only the lines that were never at hand.
class SelectedLines {
 public:
  // As many rows as one copy takes.
  static constexpr uint64_t MOST = 10000U;

  // Takes in the selected lines that are held, and forgets those no longer
  // selected. Only the first MOST selected rows count, and the last one.
  static void keep(RowListState& o_state);

  // The selected line at a place in the list, in view or not. nullptr if it was
  // never at hand, or is past those kept.
  static const Row* at(const RowListState& i_state, uint64_t i_row);

  // What a copy of these rows has, and what it lacks. i_rows are runs in row
  // order; the copy takes the first MOST rows of them.
  static RowsCopy gather(const RowListState& i_state,
                         std::span<const ui::RowRange> i_rows, CopyAs i_as);
};

}  // namespace iv::logcat
