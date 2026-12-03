#include "iv/logcat/app/bookmarks/BookmarkList.h"

#include <algorithm>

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

}  // namespace iv::logcat
