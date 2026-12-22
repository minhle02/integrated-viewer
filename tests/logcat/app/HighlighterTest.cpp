#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <string>
#include <vector>

#include "iv/logcat/api/RowText.h"
#include "iv/logcat/app/rows/Highlighter.h"

namespace iv::logcat {
namespace {

// "09:00 12 34 W Gps: lost fix" with where each field is.
Row row() {
  Row made;
  made.line = "09:00 12 34 W Gps: lost fix";
  made.clockTime = {0U, 5U};  // no date: it starts the line
  made.pid = {6U, 2U};
  made.tid = {9U, 2U};
  made.levelText = {12U, 1U};
  made.tag = {14U, 3U};
  made.message = {19U, 8U};
  made.level = LOG_LEVEL_WARNING;
  return made;
}

// The marked parts of a column.
std::vector<std::string> marked(const Highlighter& i_highlighter,
                                const LogColumn i_column) {
  const Row line = row();
  std::vector<ui::TextSpan> spans;
  i_highlighter.find(line, i_column, spans);
  const TextRange range = i_column == LOG_COLUMN_TAG   ? line.tag
                          : i_column == LOG_COLUMN_PID ? line.pid
                                                       : line.message;
  std::vector<std::string> parts;
  parts.reserve(spans.size());
  for (const ui::TextSpan& span : spans) {
    parts.emplace_back(
        RowText::of(line, range).substr(span.offset, span.length));
  }
  return parts;
}

using Parts = std::vector<std::string>;

TEST_CASE("A pattern on the line is marked in each column it touches") {
  // The search line is "09:00 12 34 W Gps: lost fix". The ':' has no column.
  Highlighter highlighter;
  highlighter.use({.line = TextMatch{"ps: lo", false},
                   .pid = {},
                   .tid = {},
                   .tag = {},
                   .message = {}});
  REQUIRE(marked(highlighter, LOG_COLUMN_TAG) == Parts{"ps"});
  REQUIRE(marked(highlighter, LOG_COLUMN_MESSAGE) == Parts{"lo"});
  REQUIRE(marked(highlighter, LOG_COLUMN_PID).empty());
  // Without the ':', it is not in the search line.
  highlighter.use({.line = TextMatch{"ps lo", false},
                   .pid = {},
                   .tid = {},
                   .tag = {},
                   .message = {}});
  REQUIRE(marked(highlighter, LOG_COLUMN_TAG).empty());
}

TEST_CASE("A pattern on a field is marked in that field only") {
  Highlighter highlighter;
  highlighter.use({.line = {},
                   .pid = {},
                   .tid = {},
                   .tag = TextMatch{"gps", true},
                   .message = TextMatch{"gps|fix", true}});
  REQUIRE(marked(highlighter, LOG_COLUMN_TAG) == Parts{"Gps"});
  REQUIRE(marked(highlighter, LOG_COLUMN_MESSAGE) == Parts{"fix"});
  // A change of pattern is taken in, and a wrong one marks nothing.
  highlighter.use({.line = {},
                   .pid = TextMatch{"1", false},
                   .tid = {},
                   .tag = TextMatch{"(", false},
                   .message = {}});
  REQUIRE(marked(highlighter, LOG_COLUMN_PID) == Parts{"1"});
  REQUIRE(marked(highlighter, LOG_COLUMN_TAG).empty());
}

TEST_CASE("The log highlights the quick filter applied, a search its own") {
  FiltersState filters;
  filters.quick.tag = TextMatch{"typed", false};
  filters.applied.quick.tag = TextMatch{"applied", false};
  const HighlightPatterns log = Highlighter::patternsOf(filters);
  REQUIRE_FALSE(log.line);
  REQUIRE(log.tag.value_or(TextMatch{}).pattern == "applied");

  SearchState search;
  search.entered = TextMatch{"typed", true};
  search.pattern = TextMatch{"found", true};
  REQUIRE(Highlighter::patternsOf(search).line.value_or(TextMatch{}).pattern ==
          "found");
}

}  // namespace
}  // namespace iv::logcat
