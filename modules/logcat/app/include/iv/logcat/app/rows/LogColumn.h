#pragma once

#include <cstdint>

namespace iv::logcat {

// A column of a table of rows.
enum LogColumn : uint8_t {
  LOG_COLUMN_TIME = 0,
  LOG_COLUMN_LINE,
  LOG_COLUMN_PID,
  LOG_COLUMN_TID,
  LOG_COLUMN_LEVEL,
  LOG_COLUMN_TAG,
  LOG_COLUMN_MESSAGE,
  LOG_COLUMN_MAX,
};

}  // namespace iv::logcat
