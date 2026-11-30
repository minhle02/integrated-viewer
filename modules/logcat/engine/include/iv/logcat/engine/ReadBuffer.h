#pragma once

#include <cstddef>
#include <optional>
#include <vector>

#include "iv/logcat/core/FilterEvaluator.h"

namespace iv::logcat {

// What a block is read into, and the filters of whoever parses it. It is lent
// to one task at a time, so the filters are never used by two threads at once.
struct ReadBuffer {
  std::vector<std::byte> bytes;
  std::optional<FilterEvaluator> filters;  // compiled by the first parse
};

}  // namespace iv::logcat
