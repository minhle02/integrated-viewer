#pragma once

#include <variant>

#include "iv/logcat/api/LineId.h"
#include "iv/logcat/api/Row.h"
#include "iv/logcat/core/Filter.h"

namespace iv::logcat {

// The user bookmarks this line.
struct BookmarkAdded {
  Row line;
};
struct BookmarkRemoved {
  LineId id;
};
// A bookmark is clicked.
struct BookmarkPressed {
  LineId id;
};
// The log is now filtered by these.
struct BookmarksFiltered {
  FilterSet filters;
};
// Other files, or none: the lines bookmarked are gone.
struct BookmarksCleared {};

using BookmarksMsg =
    std::variant<BookmarkAdded, BookmarkRemoved, BookmarkPressed,
                 BookmarksFiltered, BookmarksCleared>;

}  // namespace iv::logcat
