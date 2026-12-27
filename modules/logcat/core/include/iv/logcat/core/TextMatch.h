#pragma once

#include <string>

namespace iv::logcat {

// A pattern to look for in a field.
struct TextMatch {
  std::string pattern;  // a regular expression, in RE2 syntax
  bool ignoreCase = false;
  bool operator==(const TextMatch&) const = default;
};

}  // namespace iv::logcat
