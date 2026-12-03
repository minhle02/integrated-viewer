#pragma once

#include <cstddef>

namespace iv::logcat {

// As many lines as can be bookmarked at once. Few enough that the app itself
// can ask of each whether the filters hide it.
constexpr size_t MOST_BOOKMARKS = 20U;

}  // namespace iv::logcat
