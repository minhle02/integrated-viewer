#pragma once

#include <variant>

#include "iv/logcat/engine/LineId.h"

// What the bookmarks ask of their parent.

namespace iv::logcat {

// Show this line in the log.
struct BookmarkOpened {
  LineId line;
};

using BookmarksOut = std::variant<BookmarkOpened>;

}  // namespace iv::logcat
