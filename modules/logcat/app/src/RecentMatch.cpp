#include "iv/logcat/app/RecentMatch.h"

#include <algorithm>

namespace iv::logcat {

std::vector<Suggestion> RecentMatch::suggest(const RecentValues& i_list,
                                             const std::string_view i_query) {
  const size_t count = std::min(i_list.size(), RecentList::MAX_COUNT);
  if (i_query.empty()) {
    std::vector<Suggestion> all;
    all.reserve(count);
    for (size_t index = 0U; index < count; ++index) {
      all.push_back(Suggestion{index, 0U, 0U, {}});
    }
    return all;
  }
  const std::vector<std::string_view> values(
      i_list.begin(), i_list.begin() + static_cast<std::ptrdiff_t>(count));
  return base::FuzzyMatch::match(i_query, values, count);
}

}  // namespace iv::logcat
