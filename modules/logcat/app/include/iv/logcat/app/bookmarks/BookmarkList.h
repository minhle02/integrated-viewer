#pragma once

#include <cstdint>

#include "iv/logcat/api/LineId.h"
#include "iv/logcat/api/Row.h"
#include "iv/logcat/app/bookmarks/BookmarksState.h"

namespace iv::logcat {

// Whether a line can be bookmarked, and if not, why.
enum BookmarkChoice : uint8_t {
  BOOKMARK_CHOICE_ADD = 0,
  BOOKMARK_CHOICE_ALREADY,     // it is bookmarked
  BOOKMARK_CHOICE_FULL,        // no more bookmarks fit
  BOOKMARK_CHOICE_NOT_LOADED,  // its row has not arrived
  BOOKMARK_CHOICE_MAX,
};

// Reading the bookmarks.
class BookmarkList {
 public:
  // The bookmark of a line, or null if it has none.
  static const Bookmark* find(const BookmarksState& i_state, const LineId i_id);

  // For i_line, which is null if its row has not arrived.
  static BookmarkChoice choiceFor(const BookmarksState& i_state,
                                  const Row* const i_line);
};

}  // namespace iv::logcat
