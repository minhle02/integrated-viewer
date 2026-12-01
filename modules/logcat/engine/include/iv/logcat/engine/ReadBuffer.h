#pragma once

#include <cstddef>
#include <optional>
#include <vector>

#include "iv/logcat/core/FilterEvaluator.h"
#include "iv/logcat/core/TextMatcher.h"

namespace iv::logcat {

// What a block is read into, and the filters of whoever parses it. It is lent
// to one task at a time, so the filters are never used by two threads at once.
struct ReadBuffer {
  std::vector<std::byte> bytes;
  std::optional<FilterEvaluator> filters;  // compiled by the first parse
};

// The same for a search: what a block is read into again, and the matcher of
// whoever searches it.
struct SearchBuffer {
  std::vector<std::byte> bytes;
  std::optional<TextMatcher> matcher;  // compiled by the first match
};

}  // namespace iv::logcat
