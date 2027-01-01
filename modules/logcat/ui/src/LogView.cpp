#include "iv/logcat/ui/LogView.h"

#include <array>
#include <format>
#include <string>
#include <string_view>
#include <variant>

#include "iv/logcat/app/log/EmptyLog.h"
#include "iv/logcat/app/stream/StreamUpdate.h"
#include "iv/ui/EmptyState.h"

namespace iv::logcat {
namespace {

// Why a stream shows no line.
std::string_view wordsOf(const LogEmptiness i_empty) {
  if (i_empty == LOG_EMPTINESS_NOTHING_CAPTURED) {
    return "Nothing was captured";
  }
  if (i_empty == LOG_EMPTINESS_FILTERED_OUT) {
    return "No lines pass the filters";
  }
  if (i_empty == LOG_EMPTINESS_OPENING_DEVICE) {
    return "Opening the device's log\u2026";
  }
  return i_empty == LOG_EMPTINESS_WAITING_FIRST_LINE
             ? "Waiting for the first line\u2026"
             : "No lines to show yet";
}

}  // namespace

bool LogView::draw(const LogViewInput& i_input, const ui::Look& i_look,
                   RowTableMemory& o_memory, const mvu::Dispatch<LogMsg>& i_log,
                   const mvu::Dispatch<FilesMsg>& i_files,
                   const mvu::Dispatch<BookmarksMsg>& i_bookmarks,
                   const mvu::Dispatch<TimeMsg>& i_time) {
  const LogEmptiness empty =
      EmptyLog::of(i_input.files, i_input.stream, i_input.log);
  if (empty == LOG_EMPTINESS_NOTHING_OPEN && !i_input.offerFiles) {
    const std::string note =
        i_input.stream.chosen
            ? std::format("Press Start to stream the log of {}.",
                          *i_input.stream.chosen)
            : std::string("Choose a device in the bar above.");
    ui::EmptyState::draw({.message = "No log", .note = note}, i_look);
    return false;
  }
  if (empty == LOG_EMPTINESS_NOTHING_OPEN) {
    const std::string hint =
        i_input.offersDevices && StreamUpdate::canStart(i_input.stream)
            ? std::format("or press Start to stream from {}",
                          i_input.stream.chosen.value_or(""))
            : std::string();
    if (ui::EmptyState::draw(
            {.message = "No files open", .action = "Open files", .note = hint},
            i_look)) {
      i_files.send(FilesBrowsePressed{});
    }
    return false;
  }
  if (empty != LOG_EMPTINESS_NONE) {
    ui::EmptyState::draw({.message = wordsOf(empty)}, i_look);
    return false;
  }

  // The line number first, as in the search results: it is not part of the
  // log line, so it does not sit between its fields.
  constexpr std::array<LogColumn, 7> COLUMNS = {
      LOG_COLUMN_LINE,  LOG_COLUMN_TIME, LOG_COLUMN_PID,    LOG_COLUMN_TID,
      LOG_COLUMN_LEVEL, LOG_COLUMN_TAG,  LOG_COLUMN_MESSAGE};
  const RowTableResult result = RowTable::draw(
      {"log", COLUMNS, Highlighter::patternsOf(i_input.filters),
       i_input.bookmarks, i_input.offersLineActions, i_input.painter,
       PAINT_PANEL_LOG, i_input.maxLines, i_input.borders},
      i_input.log.rows, i_input.filters.active, i_look, o_memory);

  if (result.report) {
    i_log.send(*result.report);
  }
  if (result.copy) {
    i_log.send(*result.copy);
  }
  if (result.bookmark) {
    i_bookmarks.send(BookmarkAdded{*result.bookmark});
  }
  if (result.time) {
    i_time.send(*result.time);
  }
  return result.animating;
}

}  // namespace iv::logcat
