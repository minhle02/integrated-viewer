#pragma once

#include <string_view>
#include <vector>

#include "iv/base/FuzzyMatch.h"
#include "iv/logcat/app/RecentList.h"

namespace iv::logcat {

// A value of a recent list that a drop-down shows.
using Suggestion = base::FuzzyHit;

// Which values of a recent list match a query, and in which order.
class RecentMatch {
 public:
  // The values that FuzzyMatch finds for the query, the better match first,
  // then the newer one. All values, newest first, with no marks, for an empty
  // query.
  static std::vector<Suggestion> suggest(const RecentValues& i_list,
                                         std::string_view i_query);
};

}  // namespace iv::logcat
