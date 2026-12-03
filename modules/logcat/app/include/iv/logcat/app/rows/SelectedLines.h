#pragma once

#include <cstdint>

#include "iv/logcat/app/rows/RowListOut.h"
#include "iv/logcat/app/rows/RowListState.h"
#include "iv/ui/TableTypes.h"

namespace iv::logcat {

// The text of the selected lines, kept as the selection grows, so that copying
// reads from the files only the lines that were never at hand.
class SelectedLines {
 public:
  // As many rows as one copy takes.
  static constexpr uint64_t MOST = 10000U;

  // Takes in the selected lines that are held, and forgets those no longer
  // selected.
  static void keep(RowListState& o_state);

  // What a copy of these rows has, and what it lacks.
  static RowsCopy gather(const RowListState& i_state,
                         const ui::RowRange& i_rows);
};

}  // namespace iv::logcat
