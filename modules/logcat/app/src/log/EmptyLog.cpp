#include "iv/logcat/app/log/EmptyLog.h"

#include <variant>

#include "iv/logcat/app/stream/StreamUpdate.h"

namespace iv::logcat {

LogEmptiness EmptyLog::of(const FilesState& i_files,
                          const StreamState& i_stream, const LogState& i_log) {
  const bool streamed = StreamUpdate::isShown(i_stream);
  if (i_files.open.empty() && !streamed) {
    return LOG_EMPTINESS_NOTHING_OPEN;
  }
  if (i_log.rows.rowCount != 0U) {
    return LOG_EMPTINESS_NONE;
  }
  if (!streamed) {
    return std::holds_alternative<FilesLoaded>(i_files.phase)
               ? LOG_EMPTINESS_FILTERED_OUT
               : LOG_EMPTINESS_NONE;
  }
  if (!StreamUpdate::isActive(i_stream)) {
    return i_stream.lineCount == 0U ? LOG_EMPTINESS_NOTHING_CAPTURED
                                    : LOG_EMPTINESS_FILTERED_OUT;
  }
  if (std::holds_alternative<StreamStarting>(i_stream.phase)) {
    return LOG_EMPTINESS_OPENING_DEVICE;
  }
  return i_stream.lineCount == 0U ? LOG_EMPTINESS_WAITING_FIRST_LINE
                                  : LOG_EMPTINESS_NOT_YET;
}

}  // namespace iv::logcat
