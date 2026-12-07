#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/logcat/app/bookmarks/BookmarkLimit.h"
#include "iv/logcat/app/bookmarks/BookmarkList.h"
#include "iv/logcat/app/bookmarks/BookmarksUpdate.h"
#include "iv/mvu/Compose.h"

namespace iv::logcat {
namespace {

std::vector<BookmarksOut> apply(BookmarksState& o_state,
                                const BookmarksMsg& i_msg) {
  return mvu::Compose::child<BookmarksUpdate>(o_state, i_msg);
}

// Line i_line of the first file, as the engine would give it. i_written is the
// line from its level on, such as "E Net: disk".
Row row(const uint64_t i_line, const std::string& i_written) {
  Row made;
  made.id = {0U, i_line};
  made.lineNumber = i_line;
  made.line = "11-29 09:21:04.103  1  2 " + i_written;
  return made;
}

// Whether the bookmark of a line is greyed out, if it has one.
std::optional<bool> hidden(const BookmarksState& i_state,
                           const uint64_t i_line) {
  const Bookmark* const found = BookmarkList::find(i_state, {0U, i_line});
  if (found == nullptr) {
    return std::nullopt;
  }
  return found->hidden;
}

// Shows the errors whose message holds "disk".
FilterSet diskErrors() {
  FilterSet set;
  set.quick.levels = 1U << LOG_LEVEL_ERROR;
  set.quick.message = TextMatch{"disk$", false};
  return set;
}

TEST_CASE("A line is bookmarked once, and can be removed") {
  BookmarksState state;
  apply(state, BookmarkAdded{row(4U, "E Net: disk")});
  apply(state, BookmarkAdded{row(9U, "I Net: net")});
  apply(state, BookmarkAdded{row(4U, "E Net: disk")});
  REQUIRE(state.items.size() == 2U);
  REQUIRE(state.items[0].line.id.line == 4U);

  // The same line number in another file is another line.
  Row other = row(4U, "E Net: disk");
  other.id.segment = 1U;
  apply(state, BookmarkAdded{other});
  REQUIRE(state.items.size() == 3U);

  apply(state, BookmarkRemoved{{0U, 4U}});
  REQUIRE(state.items.size() == 2U);
  REQUIRE(!hidden(state, 4U).has_value());
  REQUIRE(hidden(state, 9U).has_value());
  // Removing what is not there does nothing.
  apply(state, BookmarkRemoved{{0U, 4U}});
  REQUIRE(state.items.size() == 2U);
}

TEST_CASE("No more bookmarks are taken than the limit") {
  BookmarksState state;
  for (uint64_t line = 0U; line < MOST_BOOKMARKS + 3U; ++line) {
    apply(state, BookmarkAdded{row(line, "I Net: x")});
  }
  REQUIRE(state.items.size() == MOST_BOOKMARKS);
}

TEST_CASE("The bookmarks the filters hide are marked, and shown again") {
  BookmarksState state;
  apply(state, BookmarkAdded{row(1U, "E Net: disk")});
  apply(state, BookmarkAdded{row(2U, "I Net: disk")});  // wrong level
  apply(state, BookmarkAdded{row(3U, "E Net: net")});   // wrong message
  // A line ending in "\r" is judged without it, as the engine judges it.
  Row windows = row(4U, "E Net: disk");
  windows.line += '\r';
  apply(state, BookmarkAdded{windows});

  apply(state, BookmarksFiltered{diskErrors()});
  REQUIRE(hidden(state, 1U) == false);
  REQUIRE(hidden(state, 2U) == true);
  REQUIRE(hidden(state, 3U) == true);
  REQUIRE(hidden(state, 4U) == false);

  // One added under filters is judged by them.
  apply(state, BookmarkAdded{row(5U, "W Net: disk")});
  REQUIRE(hidden(state, 5U) == true);

  apply(state, BookmarksFiltered{FilterSet{}});
  REQUIRE(hidden(state, 2U) == false);
  REQUIRE(hidden(state, 3U) == false);
  REQUIRE(hidden(state, 5U) == false);
}

TEST_CASE("A bookmark is hidden by the list or by the quick filter alone") {
  BookmarksState state;
  apply(state, BookmarkAdded{row(1U, "E Net: disk")});
  apply(state, BookmarkAdded{row(2U, "E Gps: disk")});
  apply(state, BookmarkAdded{row(3U, "I Net: disk")});

  // Layer 1: the list hides one tag, with a color filter that hides nothing.
  FilterSet list;
  Predicate gps;
  gps.tag = TextMatch{"Gps", false};
  list.filters.push_back(Filter{1U, FILTER_KIND_NEGATIVE, true, gps});
  list.filters.push_back(Filter{2U, FILTER_KIND_COLOR, true, gps});
  apply(state, BookmarksFiltered{list});
  REQUIRE(hidden(state, 1U) == false);
  REQUIRE(hidden(state, 2U) == true);
  REQUIRE(hidden(state, 3U) == false);

  // Layer 2: the quick filter narrows what the list shows.
  list.quick.levels = 1U << LOG_LEVEL_ERROR;
  apply(state, BookmarksFiltered{list});
  REQUIRE(hidden(state, 1U) == false);
  REQUIRE(hidden(state, 2U) == true);
  REQUIRE(hidden(state, 3U) == true);

  // A filter that is off hides nothing.
  list.filters[0].enabled = false;
  apply(state, BookmarksFiltered{list});
  REQUIRE(hidden(state, 2U) == false);
  REQUIRE(hidden(state, 3U) == true);
}

TEST_CASE("A bookmark opens its line, unless the line is hidden") {
  BookmarksState state;
  apply(state, BookmarkAdded{row(1U, "E Net: disk")});
  apply(state, BookmarkAdded{row(2U, "I Net: disk")});
  apply(state, BookmarksFiltered{diskErrors()});

  const auto out = apply(state, BookmarkPressed{{0U, 1U}});
  REQUIRE(out.size() == 1U);
  REQUIRE(std::get<BookmarkOpened>(out.front()).line.line == 1U);
  REQUIRE(apply(state, BookmarkPressed{{0U, 2U}}).empty());
  REQUIRE(apply(state, BookmarkPressed{{0U, 7U}}).empty());
}

TEST_CASE("Clearing drops the bookmarks and keeps the filters") {
  BookmarksState state;
  apply(state, BookmarksFiltered{diskErrors()});
  apply(state, BookmarkAdded{row(1U, "E Net: disk")});
  apply(state, BookmarksCleared{});
  REQUIRE(state.items.empty());
  apply(state, BookmarkAdded{row(2U, "I Net: disk")});
  REQUIRE(hidden(state, 2U) == true);
}

TEST_CASE("A line that is not logcat can be bookmarked, and filtered") {
  BookmarksState state;
  Row marker;
  marker.id = {0U, 1U};
  marker.lineNumber = 1U;
  marker.line = "--------- beginning of crash";
  apply(state, BookmarkAdded{marker});
  REQUIRE(hidden(state, 1U) == false);

  // It has no tag, so a negative tag filter leaves it, and a positive one
  // hides it.
  FilterSet list;
  Predicate net;
  net.tag = TextMatch{"Net", false};
  list.filters.push_back(Filter{1U, FILTER_KIND_NEGATIVE, true, net});
  apply(state, BookmarksFiltered{list});
  CHECK(hidden(state, 1U) == false);
  list.filters[0].kind = FILTER_KIND_POSITIVE;
  apply(state, BookmarksFiltered{list});
  CHECK(hidden(state, 1U) == true);
  // A level button hides it too: it has no level.
  apply(state, BookmarksFiltered{diskErrors()});
  CHECK(hidden(state, 1U) == true);
}

}  // namespace
}  // namespace iv::logcat
