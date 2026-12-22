#pragma once

#include <string_view>

#include "iv/logcat/api/Row.h"
#include "iv/logcat/core/LogLine.h"

namespace iv::logcat {

// The text of a row's fields.
class RowText {
 public:
  // The part of the row's line. It is valid for as long as the row is there and
  // unchanged, so do not keep it past a temporary row.
  static std::string_view of(const Row& i_row, const TextRange i_range) {
    return std::string_view(i_row.line).substr(i_range.offset, i_range.length);
  }

  // Where the whole timestamp is: from the start of the date to the end of the
  // clock time, which follow each other in the line. Empty for a line that is
  // not logcat.
  static TextRange timeRange(const Row& i_row) {
    if (i_row.clockTime.length == 0U) {
      return {};
    }
    const uint32_t end = i_row.clockTime.offset + i_row.clockTime.length;
    return {i_row.date.offset, end - i_row.date.offset};
  }

  // The whole timestamp, as timeRange says. Valid as long as of's result is.
  static std::string_view time(const Row& i_row) {
    return of(i_row, timeRange(i_row));
  }

  // The row's fields as a line, for LogLineReconstructor and LogcatLine. Valid
  // as long as of's result is.
  static LogLine logLine(const Row& i_row) {
    LogLine line;
    line.date = of(i_row, i_row.date);
    line.clockTime = of(i_row, i_row.clockTime);
    line.pid = of(i_row, i_row.pid);
    line.tid = of(i_row, i_row.tid);
    line.level = i_row.level;
    line.levelText = of(i_row, i_row.levelText);
    line.tag = of(i_row, i_row.tag);
    line.message = of(i_row, i_row.message);
    line.text = i_row.line;
    return line;
  }
};

}  // namespace iv::logcat
