#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "iv/logcat/core/Filter.h"
#include "iv/logcat/core/LogLine.h"
#include "iv/logcat/engine/LineId.h"

namespace iv::logcat {

// A parsed line sent out of the engine. Unlike LogLine it owns its text.
struct Row {
  LineId id;
  std::string time;
  uint32_t pid = 0U;
  uint32_t tid = 0U;
  LogLevel level = LOG_LEVEL_UNKNOWN;
  std::string tag;
  std::string message;
  uint64_t lineNumber = 0U;  // among the lines of all files, from 0
  // The color and positive filters that match, in the order of the set.
  std::vector<FilterId> matchingFilters;
};

}  // namespace iv::logcat
