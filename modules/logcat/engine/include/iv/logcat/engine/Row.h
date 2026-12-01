#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "iv/logcat/core/Filter.h"
#include "iv/logcat/core/LogLine.h"
#include "iv/logcat/engine/LineId.h"

namespace iv::logcat {

// A part of a row's line, as positions, so that it stays right when the row is
// copied or moved. RowText gives the text.
struct TextRange {
  uint32_t offset = 0U;
  uint32_t length = 0U;
};

// A parsed line sent out of the engine. Unlike LogLine it owns its text.
struct Row {
  LineId id;
  std::string line;  // as written in the file, without the line ending
  TextRange time;
  TextRange pid;
  TextRange tid;
  TextRange levelText;
  TextRange tag;
  TextRange message;
  LogLevel level = LOG_LEVEL_UNKNOWN;
  uint64_t lineNumber = 0U;  // among the lines of all files, from 0
  // The color and positive filters that match, in the order of the set.
  std::vector<FilterId> matchingFilters;
};

}  // namespace iv::logcat
