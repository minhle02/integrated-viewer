#pragma once

#include <optional>

#include "iv/logcat/app/bookmarks/BookmarksState.h"
#include "iv/logcat/app/rows/RowListState.h"
#include "iv/logcat/engine/Row.h"
#include "iv/ui/Look.h"
#include "iv/ui/TableTypes.h"

namespace iv::logcat {

// What the menu is about.
struct RowMenuInput {
  bool open = false;  // bring it up now, at the mouse
  const RowListState& list;
  const BookmarksState& bookmarks;
};

// What the user chose, for the view to send on.
struct RowMenuResult {
  std::optional<ui::RowRange> copy;
  std::optional<Row> bookmark;
};

// The right-click menu of a list of rows: copying the selected lines, and
// bookmarking when one line alone is selected. Call it every frame.
class RowMenu {
 public:
  static RowMenuResult draw(const RowMenuInput& i_input,
                            const ui::Look& i_look);
};

}  // namespace iv::logcat
