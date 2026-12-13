#pragma once

#include <cstdint>

#include "iv/logcat/app/files/FilesState.h"
#include "iv/logcat/app/log/LogState.h"
#include "iv/logcat/app/stream/StreamState.h"

namespace iv::logcat {

// Why the log shows no row, for a UI to put into words.
enum LogEmptiness : uint8_t {
  LOG_EMPTINESS_NONE = 0,  // the table is shown, with or without rows yet
  LOG_EMPTINESS_NOTHING_OPEN,
  LOG_EMPTINESS_NOTHING_CAPTURED,  // the stream ended without a line
  LOG_EMPTINESS_FILTERED_OUT,      // no line passes the filters
  LOG_EMPTINESS_OPENING_DEVICE,
  LOG_EMPTINESS_WAITING_FIRST_LINE,
  LOG_EMPTINESS_NOT_YET,  // lines are there, and none is shown so far
  LOG_EMPTINESS_MAX,
};

class EmptyLog {
 public:
  static LogEmptiness of(const FilesState& i_files, const StreamState& i_stream,
                         const LogState& i_log);
};

}  // namespace iv::logcat
