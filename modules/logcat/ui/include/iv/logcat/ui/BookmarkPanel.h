#pragma once

#include "iv/logcat/app/bookmarks/BookmarksMsg.h"
#include "iv/logcat/app/bookmarks/BookmarksState.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"

namespace iv::logcat {

// The bookmarked lines. Those the filters hide are greyed out.
class BookmarkPanel {
 public:
  // How high the panel wants to be. It does not change with the bookmarks, so
  // that the panels around it stay where they are.
  static float height();

  static void draw(const BookmarksState& i_state, const ui::Look& i_look,
                   const mvu::Dispatch<BookmarksMsg>& i_dispatch);
};

}  // namespace iv::logcat
