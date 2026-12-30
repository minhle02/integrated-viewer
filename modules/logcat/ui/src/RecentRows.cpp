#include "iv/logcat/ui/RecentRows.h"

#include <utility>

#include "iv/logcat/app/RecentMatch.h"

namespace iv::logcat {

FieldGroup RecentRows::of(const RecentValues& i_recent,
                          const std::string_view i_query) {
  FieldGroup group;
  for (Suggestion& found : RecentMatch::suggest(i_recent, i_query)) {
    group.rows.push_back({.text = i_recent[found.index],
                          .detail = {},
                          .marks = std::move(found.marks),
                          .guess = found.distance > 0U});
  }
  return group;
}

}  // namespace iv::logcat
