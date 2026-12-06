#pragma once

#include "iv/logcat/api/LineId.h"
#include "iv/logcat/app/bookmarks/BookmarksState.h"

namespace iv::logcat {

// Reading the bookmarks.
class BookmarkList {
 public:
  // The bookmark of a line, or null if it has none.
  static const Bookmark* find(const BookmarksState& i_state, const LineId i_id);
};

}  // namespace iv::logcat
