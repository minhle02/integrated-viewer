#pragma once

#include "iv/logcat/app/bookmarks/BookmarksMsg.h"
#include "iv/logcat/app/bookmarks/BookmarksOut.h"
#include "iv/logcat/app/bookmarks/BookmarksState.h"
#include "iv/mvu/Step.h"

namespace iv::logcat {

// The bookmarked lines. Which of them the filters hide is worked out here, with
// the parser and the evaluator the engine itself uses, so the two agree.
class BookmarksUpdate {
 public:
  using State = BookmarksState;
  using Msg = BookmarksMsg;
  using Out = BookmarksOut;

  static mvu::Step<BookmarksState, BookmarksOut> apply(
      BookmarksState i_state, const BookmarksMsg& i_msg);
};

}  // namespace iv::logcat
