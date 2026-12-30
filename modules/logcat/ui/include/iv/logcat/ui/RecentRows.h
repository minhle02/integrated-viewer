#pragma once

#include <string_view>

#include "iv/logcat/app/RecentList.h"
#include "iv/logcat/ui/FieldSuggester.h"

namespace iv::logcat {

// The recent values of a field, as rows of its drop-down.
class RecentRows {
 public:
  // The values that match i_query, the best first. The text of a row is the
  // whole value. The group has no heading.
  static FieldGroup of(const RecentValues& i_recent, std::string_view i_query);
};

}  // namespace iv::logcat
