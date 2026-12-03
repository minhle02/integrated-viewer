#pragma once

#include <vector>

#include "iv/logcat/core/Filter.h"
#include "iv/logcat/engine/Row.h"

namespace iv::logcat {

struct Bookmark {
  // A copy, so that it can be shown and judged without the engine.
  Row line;
  // The filters hide the line, so the bookmark cannot be followed.
  bool hidden = false;
};

struct BookmarksState {
  std::vector<Bookmark> items;  // in the order they were added
  FilterSet filters;            // those applied, which decide what is hidden
};

}  // namespace iv::logcat
