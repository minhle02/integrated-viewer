#pragma once

#include <string>
#include <string_view>

namespace iv::logcat {

// How what the user typed becomes a pattern for the engine.
class SearchPattern {
 public:
  // A pattern that finds the text as it is: every ASCII punctuation mark is
  // escaped, so that none means anything to the regular expression. Letters,
  // digits, spaces and non-ASCII characters are left as they are.
  static std::string literal(std::string_view i_text);
};

}  // namespace iv::logcat
