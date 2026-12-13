#pragma once

#include <optional>

#include "iv/logcat/api/Row.h"
#include "iv/logcat/api/RowText.h"
#include "iv/logcat/app/rows/LogColumn.h"

namespace iv::logcat {

// What of a row's line each column shows.
class RowCells {
 public:
  // Where a column's text is in the line. Nothing for the column of line
  // numbers, which is not part of the line.
  static std::optional<TextRange> range(const Row& i_row,
                                        const LogColumn i_column) {
    switch (i_column) {
      case LOG_COLUMN_TIME:
        return RowText::timeRange(i_row);
      case LOG_COLUMN_PID:
        return i_row.pid;
      case LOG_COLUMN_TID:
        return i_row.tid;
      case LOG_COLUMN_LEVEL:
        return i_row.levelText;
      case LOG_COLUMN_TAG:
        return i_row.tag;
      case LOG_COLUMN_MESSAGE:
        return i_row.message;
      default:
        return std::nullopt;
    }
  }
};

}  // namespace iv::logcat
