#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <string>
#include <vector>

#include "iv/logcat/api/RowText.h"
#include "iv/logcat/ui/Format.h"
#include "iv/logcat/ui/Highlighter.h"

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
  // The row as shown is "09:00 12 34 W Gps lost fix".
  Highlighter highlighter;
  highlighter.use({.line = TextMatch{"ps lo", false},
                   .pid = {},
                   .tid = {},
                   .tag = {},
                   .message = {}});
  REQUIRE(marked(highlighter, LOG_COLUMN_TAG) == Parts{"ps"});
  REQUIRE(marked(highlighter, LOG_COLUMN_MESSAGE) == Parts{"lo"});
  REQUIRE(marked(highlighter, LOG_COLUMN_PID).empty());
  // As written, with the ':', it is not in the row as shown.
  highlighter.use({.line = TextMatch{"ps: lo", false},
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

TEST_CASE("Counts have commas, and filters are summed up in words") {
  REQUIRE(Format::count(0U) == "0");
  REQUIRE(Format::count(999U) == "999");
  REQUIRE(Format::count(1000U) == "1,000");
  REQUIRE(Format::count(75'000'000U) == "75,000,000");
  Predicate when;
  REQUIRE(Format::conditions(when).empty());
  when.levels = (1U << LOG_LEVEL_WARNING) | (1U << LOG_LEVEL_ERROR);
  when.tag = TextMatch{"Gps", false};
  REQUIRE(Format::conditions(when) == "levels: W E, tag: Gps");
}

}  // namespace
}  // namespace iv::logcat
