#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <map>
#include <string>
#include <variant>
#include <vector>

#include "iv/logcat/app/copy/CopyUpdate.h"
#include "iv/mvu/Compose.h"

namespace iv::logcat {
namespace {

std::vector<CopyOut> apply(CopyState& o_state, const CopyMsg& i_msg) {
  return mvu::Compose::child<CopyUpdate>(o_state, i_msg);
}

// The text for the clipboard, or nothing.
std::string textOf(const std::vector<CopyOut>& i_out) {
  if (i_out.size() != 1U) {
    return {};
  }
  const auto* const ready = std::get_if<CopyTextReady>(&i_out.front());
  return ready == nullptr ? std::string() : ready->text;
}

// Rows of lines that are not logcat, which copy as they are.
std::vector<Row> rows(const std::vector<std::string>& i_lines) {
  std::vector<Row> made(i_lines.size());
  for (size_t index = 0U; index < i_lines.size(); ++index) {
    made[index].line = i_lines[index];
    made[index].message = {0U, static_cast<uint32_t>(i_lines[index].size())};
  }
  return made;
}

// Rows 4 and 7 are at hand; 5, 6 and 8 are not.
CopyStarted withGaps() {
  return {
      PANEL_LOG, {{4U, "four"}, {7U, "seven"}}, {{5U, 2U}, {8U, 1U}}, false};
}

TEST_CASE("Lines all at hand are copied at once, in row order") {
  CopyState state;
  const auto out =
      apply(state, CopyStarted{PANEL_LOG, {{9U, "b"}, {2U, "a"}}, {}, false});
  REQUIRE(textOf(out) == "a\nb");
  const auto* const done = std::get_if<CopyDone>(&state.phase);
  REQUIRE(done != nullptr);
  REQUIRE(done->lineCount == 2U);
}

TEST_CASE("Lines not at hand are asked for, and put in their places") {
  CopyState state;
  const auto asked = apply(state, withGaps());
  REQUIRE(asked.size() == 1U);
  const FetchCopy& fetch = std::get<CopyRowsWanted>(asked.front()).fetch;
  REQUIRE(fetch.spans.size() == 2U);
  REQUIRE(std::holds_alternative<CopyCollecting>(state.phase));

  REQUIRE(apply(state, CopyArrived{fetch.ticket + 1U, rows({"x"})}).empty());
  const auto out =
      apply(state, CopyArrived{fetch.ticket, rows({"five", "six", "eight"})});
  REQUIRE(textOf(out) == "four\nfive\nsix\nseven\neight");
}

TEST_CASE("A row arrived is copied as a logcat line rebuilt from its fields") {
  CopyState state;
  const auto asked =
      apply(state, CopyStarted{PANEL_LOG, {}, {{0U, 1U}}, false});
  const FetchCopy& fetch = std::get<CopyRowsWanted>(asked.front()).fetch;
  // As a cache gives it: one space between the fields.
  Row row;
  row.line = "11-29 09:21:04.101 1277 1356 D MNLD sample";
  row.date = {0U, 5U};
  row.clockTime = {6U, 12U};
  row.pid = {19U, 4U};
  row.tid = {24U, 4U};
  row.levelText = {29U, 1U};
  row.level = LOG_LEVEL_DEBUG;
  row.tag = {31U, 4U};
  row.message = {36U, 6U};

  const auto out = apply(state, CopyArrived{fetch.ticket, {row}});

  REQUIRE(textOf(out) == "11-29 09:21:04.101  1277  1356 D MNLD    : sample");
}

TEST_CASE("If some lines cannot be read, nothing is copied") {
  CopyState state;
  apply(state, withGaps());
  REQUIRE(apply(state, CopyArrived{1U, rows({"five"})}).empty());
  REQUIRE(std::holds_alternative<CopyIncomplete>(state.phase));
}

TEST_CASE("A new copy replaces one being collected, and so does a drop") {
  CopyState state;
  apply(state, withGaps());
  apply(state, withGaps());
  REQUIRE(apply(state, CopyArrived{1U, rows({"a", "b", "c"})}).empty());
  REQUIRE(std::holds_alternative<CopyCollecting>(state.phase));

  apply(state, CopyDropped{PANEL_SEARCH});
  REQUIRE(std::holds_alternative<CopyCollecting>(state.phase));
  apply(state, CopyDropped{PANEL_LOG});
  REQUIRE(std::holds_alternative<CopyIdle>(state.phase));
  REQUIRE(apply(state, CopyArrived{2U, rows({"a", "b", "c"})}).empty());
}

TEST_CASE("Copying no rows does nothing") {
  CopyState state;
  REQUIRE(apply(state, CopyStarted{}).empty());
  REQUIRE(std::holds_alternative<CopyIdle>(state.phase));
}

}  // namespace
}  // namespace iv::logcat
