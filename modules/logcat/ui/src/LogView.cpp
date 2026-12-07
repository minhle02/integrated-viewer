#include "iv/logcat/ui/LogView.h"

#include <array>
#include <format>
#include <string>
#include <string_view>
#include <variant>

#include "iv/logcat/app/stream/StreamUpdate.h"
#include "iv/ui/EmptyState.h"

namespace iv::logcat {
namespace {

// Why a stream shows no line.
std::string_view emptyStream(const StreamState& i_stream) {
  if (!StreamUpdate::isActive(i_stream)) {
    return i_stream.lineCount == 0U ? "Nothing was captured"
                                    : "No lines pass the filters";
  }
  if (std::holds_alternative<StreamStarting>(i_stream.phase)) {
    return "Opening the device's log\u2026";
  }
  return i_stream.lineCount == 0U ? "Waiting for the first line\u2026"
                                  : "No lines to show yet";
}

}  // namespace

bool LogView::draw(const LogViewInput& i_input, const ui::Look& i_look,
                   RowTableMemory& o_memory, const mvu::Dispatch<LogMsg>& i_log,
                   const mvu::Dispatch<FilesMsg>& i_files,
                   const mvu::Dispatch<BookmarksMsg>& i_bookmarks) {
  const bool streamed = StreamUpdate::isShown(i_input.stream);
  if (i_input.files.open.empty() && !streamed) {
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
  if (streamed && i_input.log.rows.rowCount == 0U) {
    ui::EmptyState::draw({.message = emptyStream(i_input.stream)}, i_look);
    return false;
  }
  if (i_input.log.rows.rowCount == 0U &&
      std::holds_alternative<FilesLoaded>(i_input.files.phase)) {
    ui::EmptyState::draw({.message = "No lines pass the filters"}, i_look);
    return false;
  }

  // The line number first, as in the search results: it is not part of the
  // log line, so it does not sit between its fields.
  constexpr std::array<LogColumn, 7> COLUMNS = {
      LOG_COLUMN_LINE,  LOG_COLUMN_TIME, LOG_COLUMN_PID,    LOG_COLUMN_TID,
      LOG_COLUMN_LEVEL, LOG_COLUMN_TAG,  LOG_COLUMN_MESSAGE};
  // What is highlighted is what the rows were chosen by.
  const Predicate& quick = i_input.filters.applied.quick;
  const RowTableResult result = RowTable::draw(
      {"log",
       COLUMNS,
       {std::nullopt, quick.pid, quick.tid, quick.tag, quick.message},
       i_input.bookmarks},
      i_input.log.rows, i_input.filters.items, i_look, o_memory);

  if (result.report) {
    i_log.send(*result.report);
  }
  if (result.copy) {
    i_log.send(RowsCopyPressed{*result.copy});
  }
  if (result.bookmark) {
    i_bookmarks.send(BookmarkAdded{*result.bookmark});
  }
  return result.animating;
}

}  // namespace iv::logcat
