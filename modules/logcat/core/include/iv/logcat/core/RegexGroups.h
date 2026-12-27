#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "iv/logcat/core/TextFinder.h"

namespace iv::logcat {

// The groups of a regular expression, to give each a color.
struct PatternGroups {
  // Where each group is in the pattern, in the order of the '(' of a capture
  // group, or of the branches.
  std::vector<MatchSpan> groups;
  // For plain branches: the pattern with each branch in parentheses, so that a
  // match says which branch it is.
  std::optional<std::string> branched;
};

// Reads patterns of RE2. The capture groups, or else, when the pattern is only
// plain texts with '|' between them, such as "App|Data", its branches. A plain
// text is made of characters that mean themselves, and of ASCII punctuation
// after '\'. Any other pattern has no groups.
class RegexGroups {
 public:
  static PatternGroups of(const std::string_view i_pattern);
};

}  // namespace iv::logcat
