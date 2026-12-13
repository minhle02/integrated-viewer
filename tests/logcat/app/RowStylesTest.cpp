#include <catch2/catch_test_macros.hpp>
#include <optional>
#include <vector>

#include "iv/logcat/app/bookmarks/BookmarkLimit.h"
#include "iv/logcat/app/bookmarks/BookmarkList.h"
#include "iv/logcat/app/log/EmptyLog.h"
#include "iv/logcat/app/rows/RowStyles.h"

namespace iv::logcat {
namespace {

// A list that holds one row of this level, which these filters match.
RowListState listOf(const LogLevel i_level,
                    const std::vector<FilterId>& i_marks = {}) {
  RowListState list;
  Row row;
  row.level = i_level;
  list.rowCount = 2U;
  list.held = {row};
  list.marks = {i_marks};
  return list;
}

ui::RowStyle styleOf(const LogLevel i_level) {
  return RowStyles::of(listOf(i_level), {}, 0U).value_or(ui::RowStyle{});
}

TEST_CASE("Without a filter a row is colored by its level") {
  REQUIRE(styleOf(LOG_LEVEL_ERROR).mark == ui::MARK_COLOR_RED);
  REQUIRE(styleOf(LOG_LEVEL_FATAL).mark == ui::MARK_COLOR_RED);
  REQUIRE(styleOf(LOG_LEVEL_WARNING).mark == ui::MARK_COLOR_YELLOW);
  REQUIRE_FALSE(styleOf(LOG_LEVEL_WARNING).wholeRow);
  REQUIRE_FALSE(styleOf(LOG_LEVEL_INFO).mark);
  REQUIRE_FALSE(styleOf(LOG_LEVEL_INFO).dim);
  REQUIRE(styleOf(LOG_LEVEL_DEBUG).dim);
  REQUIRE(styleOf(LOG_LEVEL_UNKNOWN).faint);
}

TEST_CASE("A filter's color takes the whole row, and a row not held has none") {
  FilterItem item;
  item.filter.id = 7U;
  item.filter.kind = FILTER_KIND_COLOR;
  item.color = ui::MARK_COLOR_TEAL;
  const RowListState list = listOf(LOG_LEVEL_ERROR, {7U});
  const ui::RowStyle style =
      RowStyles::of(list, {item}, 0U).value_or(ui::RowStyle{});
  REQUIRE(style.mark == ui::MARK_COLOR_TEAL);
  REQUIRE(style.wholeRow);
  REQUIRE_FALSE(RowStyles::of(list, {item}, 1U));
}

TEST_CASE("A line can be bookmarked once, and while there is room") {
  BookmarksState bookmarks;
  Row line;
  line.id = {0U, 3U};
  REQUIRE(BookmarkList::choiceFor(bookmarks, &line) == BOOKMARK_CHOICE_ADD);
  REQUIRE(BookmarkList::choiceFor(bookmarks, nullptr) ==
          BOOKMARK_CHOICE_NOT_LOADED);
  bookmarks.items.push_back({line});
  REQUIRE(BookmarkList::choiceFor(bookmarks, &line) == BOOKMARK_CHOICE_ALREADY);
  while (bookmarks.items.size() < MOST_BOOKMARKS) {
    bookmarks.items.push_back({line});
  }
  Row other;
  other.id = {0U, 4U};
  REQUIRE(BookmarkList::choiceFor(bookmarks, &other) == BOOKMARK_CHOICE_FULL);
  REQUIRE(BookmarkList::choiceFor(bookmarks, nullptr) == BOOKMARK_CHOICE_FULL);
}

TEST_CASE("The log says why it shows no row") {
  FilesState files;
  StreamState stream;
  LogState log;
  REQUIRE(EmptyLog::of(files, stream, log) == LOG_EMPTINESS_NOTHING_OPEN);

  files.open = {{ports::VOLUME_ID_FILES, "a.log"}};
  files.phase = FilesLoading{};
  REQUIRE(EmptyLog::of(files, stream, log) == LOG_EMPTINESS_NONE);
  files.phase = FilesLoaded{};
  REQUIRE(EmptyLog::of(files, stream, log) == LOG_EMPTINESS_FILTERED_OUT);
  log.rows.rowCount = 1U;
  REQUIRE(EmptyLog::of(files, stream, log) == LOG_EMPTINESS_NONE);

  files.open.clear();
  log.rows.rowCount = 0U;
  stream.phase = StreamStarting{};
  REQUIRE(EmptyLog::of(files, stream, log) == LOG_EMPTINESS_OPENING_DEVICE);
  stream.phase = StreamRunning{};
  REQUIRE(EmptyLog::of(files, stream, log) == LOG_EMPTINESS_WAITING_FIRST_LINE);
  stream.lineCount = 5U;
  REQUIRE(EmptyLog::of(files, stream, log) == LOG_EMPTINESS_NOT_YET);
  stream.phase = StreamStopped{};
  REQUIRE(EmptyLog::of(files, stream, log) == LOG_EMPTINESS_FILTERED_OUT);
  stream.lineCount = 0U;
  REQUIRE(EmptyLog::of(files, stream, log) == LOG_EMPTINESS_NOTHING_CAPTURED);
}

}  // namespace
}  // namespace iv::logcat
