#pragma once

#include <cstdint>
#include <string>

#include "iv/logcat/api/LineId.h"
#include "iv/logcat/core/LogLine.h"

namespace iv::logcat {

// A part of a row's line, as positions, so that it stays right when the row is
// copied or moved. RowText gives the text.
struct TextRange {
  uint32_t offset = 0U;
  uint32_t length = 0U;
};

// A line sent out of the engine. Unlike LogLine it owns its text. A line that
// is not logcat has level unknown, a message that is its whole line, and empty
// ranges for the other fields.
struct Row {
  LineId id;
  std::string line;     // as written in the file, without the line ending
  TextRange date;       // "MM-DD" or "YYYY-MM-DD"
  TextRange clockTime;  // "HH:MM:SS.mmm", after the date
  TextRange pid;
  TextRange tid;
  TextRange levelText;
  TextRange tag;
  TextRange message;
  LogLevel level = LOG_LEVEL_UNKNOWN;
  uint64_t lineNumber = 0U;  // among the lines of all files, from 0
};

}  // namespace iv::logcat
