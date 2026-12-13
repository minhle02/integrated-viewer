#include "iv/logcat/app/bookmarks/BookmarkList.h"

#include <algorithm>

#include "iv/logcat/app/bookmarks/BookmarkLimit.h"

namespace iv::logcat {

const Bookmark* BookmarkList::find(const BookmarksState& i_state,
                                   const LineId i_id) {
  const auto found =
      std::ranges::find_if(i_state.items, [i_id](const Bookmark& i_one) {
        return i_one.line.id.segment == i_id.segment &&
               i_one.line.id.line == i_id.line;
      });
  return found == i_state.items.end() ? nullptr : &*found;
}

BookmarkChoice BookmarkList::choiceFor(const BookmarksState& i_state,
                                       const Row* const i_line) {
  if (i_line != nullptr && find(i_state, i_line->id) != nullptr) {
    return BOOKMARK_CHOICE_ALREADY;
  }
  if (i_state.items.size() >= MOST_BOOKMARKS) {
    return BOOKMARK_CHOICE_FULL;
  }
  return i_line == nullptr ? BOOKMARK_CHOICE_NOT_LOADED : BOOKMARK_CHOICE_ADD;
}

}  // namespace iv::logcat
