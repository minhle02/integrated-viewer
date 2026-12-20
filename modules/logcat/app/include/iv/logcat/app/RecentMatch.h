#pragma once

#include <cstddef>
#include <string_view>
#include <vector>

#include "iv/logcat/app/RecentList.h"

namespace iv::logcat {

// A value of a recent list that a drop-down shows.
struct Suggestion {
  size_t index = 0U;          // in the recent list
  size_t distance = 0U;       // 0: all of the query, in order
  size_t spread = 0U;         // other characters between the marks
  std::vector<size_t> marks;  // byte offsets of the matched characters
};

// Which values of a recent list match a query, and in which order. It compares
// bytes, and it folds ASCII letters to one case.
class RecentMatch {
 public:
  // 0 for a query of 1 or 2 characters, 1 for 3 to 5, 2 for 6 or more.
  static size_t allowedDistance(size_t i_queryLength);

  // The largest spread that shows: 3 times the length of the query.
  static size_t allowedSpread(size_t i_queryLength);

  // The values with a distance that the query allows and a spread that it
  // allows, by distance, then spread, then newest first. All values, newest
  // first, with no marks, for an empty query.
  static std::vector<Suggestion> suggest(const RecentValues& i_list,
                                         std::string_view i_query);
};

}  // namespace iv::logcat
