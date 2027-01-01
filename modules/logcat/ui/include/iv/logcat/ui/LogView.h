#pragma once

#include "iv/logcat/app/bookmarks/BookmarksMsg.h"
#include "iv/logcat/app/bookmarks/BookmarksState.h"
#include "iv/logcat/app/files/FilesMsg.h"
#include "iv/logcat/app/files/FilesState.h"
#include "iv/logcat/app/filters/FiltersState.h"
#include "iv/logcat/app/log/LogMsg.h"
#include "iv/logcat/app/log/LogState.h"
#include "iv/logcat/app/stream/StreamState.h"
#include "iv/logcat/app/time/TimeMsg.h"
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
  // Whether the right-click menu offers a bookmark and the time filter. Without
  // it, copies only.
  bool offersLineActions = true;
  // Whether, with nothing open, the view offers to open files. Without it, it
  // speaks of the stream alone.
  bool offerFiles = true;
  LogPainter* painter = nullptr;
  // The most lines of text that a message takes.
  uint32_t maxLines = 1U;
  // Whether lines separate the rows and the columns.
  bool borders = false;
};

// The log table, in the space left.
class LogView {
 public:
  // Whether it needs another frame although no input may come.
  static bool draw(const LogViewInput& i_input, const ui::Look& i_look,
                   RowTableMemory& o_memory, const mvu::Dispatch<LogMsg>& i_log,
                   const mvu::Dispatch<FilesMsg>& i_files,
                   const mvu::Dispatch<BookmarksMsg>& i_bookmarks,
                   const mvu::Dispatch<TimeMsg>& i_time);
};

}  // namespace iv::logcat
