#include "iv/logcat/app/RecentList.h"

#include <algorithm>
#include <string>
#include <string_view>

namespace iv::logcat {

bool RecentList::pushed(RecentValues& o_list, const std::string_view i_value) {
  if (i_value.empty() || i_value.size() > MAX_LENGTH ||
      (!o_list.empty() && o_list.front() == i_value)) {
    return false;
  }
  std::erase(o_list, i_value);
  o_list.insert(o_list.begin(), std::string(i_value));
  if (o_list.size() > MAX_COUNT) {
    o_list.resize(MAX_COUNT);
  }
  return true;
}

}  // namespace iv::logcat
