#include "iv/logcat/ui/LogView.h"

#include <array>
#include <variant>

#include "iv/ui/EmptyState.h"

namespace iv::logcat {

bool LogView::draw(const LogViewInput& i_input, const ui::Look& i_look,
                   RowTableMemory& o_memory, const mvu::Dispatch<LogMsg>& i_log,
                   const mvu::Dispatch<FilesMsg>& i_files,
                   const mvu::Dispatch<BookmarksMsg>& i_bookmarks) {
  if (i_input.files.open.empty()) {
    if (ui::EmptyState::draw(
            {.message = "No files open", .action = "Open files"}, i_look)) {
      i_files.send(FilesBrowsePressed{});
    }
    return false;
  }
  if (i_input.log.rows.rowCount == 0U &&
      std::holds_alternative<FilesLoaded>(i_input.files.phase)) {
    ui::EmptyState::draw({.message = "No lines pass the filters"}, i_look);
    return false;
  }

  constexpr std::array<LogColumn, 7> COLUMNS = {
      LOG_COLUMN_TIME,  LOG_COLUMN_LINE, LOG_COLUMN_PID,    LOG_COLUMN_TID,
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
