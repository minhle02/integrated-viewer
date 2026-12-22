#pragma once

#include <optional>

#include "iv/logcat/api/Row.h"
#include "iv/logcat/app/bookmarks/BookmarksState.h"
#include "iv/logcat/app/rows/RowListMsg.h"
#include "iv/logcat/app/rows/RowListState.h"
#include "iv/ui/Look.h"

namespace iv::logcat {

// What the menu is about.
struct RowMenuInput {
  bool open = false;  // bring it up now, at the mouse
  const RowListState& list;
  const BookmarksState& bookmarks;
  // Whether to offer a bookmark. Without it, copies only.
  bool offerBookmark = true;
};

// What the user chose, for the view to send on.
struct RowMenuResult {
  std::optional<RowsCopyPressed> copy;
  std::optional<Row> bookmark;
};

// The right-click menu of a list of rows: copying the selected lines, whole or
// a field of them or as a filter, and bookmarking when one line alone is
// selected and the menu offers it. Call it every frame.
class RowMenu {
 public:
  static RowMenuResult draw(const RowMenuInput& i_input,
                            const ui::Look& i_look);
};

}  // namespace iv::logcat
