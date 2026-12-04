#pragma once

#include "iv/logcat/app/bookmarks/BookmarksMsg.h"
#include "iv/logcat/app/bookmarks/BookmarksState.h"
#include "iv/logcat/app/files/FilesMsg.h"
#include "iv/logcat/app/files/FilesState.h"
#include "iv/logcat/app/filters/FiltersState.h"
#include "iv/logcat/app/log/LogMsg.h"
#include "iv/logcat/app/log/LogState.h"
#include "iv/logcat/app/stream/StreamState.h"
#include "iv/logcat/ui/RowTable.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"

namespace iv::logcat {

// What the log view reads: its own state, and what it needs of others'.
struct LogViewInput {
  const LogState& log;
  const FilesState& files;
  const FiltersState& filters;  // row colors, and what to highlight
  const BookmarksState& bookmarks;
  const StreamState& stream;
  bool offersDevices = false;
};

// The log table, in the space left.
class LogView {
 public:
  // Whether it needs another frame although no input may come.
  static bool draw(const LogViewInput& i_input, const ui::Look& i_look,
                   RowTableMemory& o_memory, const mvu::Dispatch<LogMsg>& i_log,
                   const mvu::Dispatch<FilesMsg>& i_files,
                   const mvu::Dispatch<BookmarksMsg>& i_bookmarks);
};

}  // namespace iv::logcat
