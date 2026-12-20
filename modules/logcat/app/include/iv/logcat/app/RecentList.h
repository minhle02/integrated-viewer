#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace iv::logcat {

// The values that the user recently used in one field, newest first.
using RecentValues = std::vector<std::string>;

class RecentList {
 public:
  static constexpr size_t MAX_COUNT = 20U;
  static constexpr size_t MAX_LENGTH = 1000U;

  // Puts the value at the top, removes its copy, and drops the oldest past
  // MAX_COUNT. False if the list did not change: the value is empty, is longer
  // than MAX_LENGTH, or is the top already.
  static bool pushed(RecentValues& o_list, std::string_view i_value);
};

}  // namespace iv::logcat
