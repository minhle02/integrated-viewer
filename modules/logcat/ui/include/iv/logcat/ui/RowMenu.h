#pragma once

#include <optional>

#include "iv/logcat/api/Row.h"
#include "iv/logcat/app/bookmarks/BookmarksState.h"
#include "iv/logcat/app/rows/RowListMsg.h"
#include "iv/logcat/app/rows/RowListState.h"
#include "iv/logcat/app/time/TimeMsg.h"
#include "iv/ui/Look.h"

namespace iv::logcat {

// What the menu is about.
struct RowMenuInput {
  bool open = false;  // bring it up now, at the mouse
  const RowListState& list;
  const BookmarksState& bookmarks;
  // Whether to offer a bookmark, and to limit the log to the time of the lines.
  // Without it, copies only.
  bool offersLineActions = true;
};

// What the user chose, for the view to send on.
struct RowMenuResult {
  std::optional<RowsCopyPressed> copy;
  std::optional<Row> bookmark;
  std::optional<TimeMsg> time;  // limits for the time filter
};

// The right-click menu of a list of rows: copying the selected lines, whole or
// a field of them or as a filter. When one line alone is selected and the menu
// offers it, also bookmarking, and a time filter from or up to its time. With
// more lines, a time filter from the first of them to the last. Call it every
// frame.
class RowMenu {
 public:
  static RowMenuResult draw(const RowMenuInput& i_input,
                            const ui::Look& i_look);
};

}  // namespace iv::logcat
