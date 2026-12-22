#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <map>
#include <string>
#include <variant>
#include <vector>

#include "iv/logcat/app/copy/CopyText.h"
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

// Rows at hand, by row number, of lines that are not logcat.
std::map<uint64_t, Row> atHand(const std::map<uint64_t, std::string>& i_lines) {
  std::map<uint64_t, Row> made;
  for (const auto& [number, line] : i_lines) {
    made.emplace(number, rows({line}).front());
  }
  return made;
}

// Rows 4 and 7 are at hand; 5, 6 and 8 are not.
CopyStarted withGaps() {
  return {.from = PANEL_LOG,
          .rows = atHand({{4U, "four"}, {7U, "seven"}}),
          .missing = {{5U, 2U}, {8U, 1U}}};
}

// A logcat line of file i_file, as a cache gives it: one space between fields.
Row logcat(const uint32_t i_file, const std::string& i_pid,
           const std::string& i_tag, const std::string& i_message) {
  Row row;
  row.id.segment = i_file;
  row.line = "11-29 09:21:04.101 " + i_pid + " 7 W " + i_tag + " " + i_message;
  const auto pid = static_cast<uint32_t>(i_pid.size());
  const auto tag = static_cast<uint32_t>(i_tag.size());
  row.date = {0U, 5U};
  row.clockTime = {6U, 12U};
  row.pid = {19U, pid};
  row.tid = {20U + pid, 1U};
  row.levelText = {22U + pid, 1U};
  row.level = LOG_LEVEL_WARNING;
  row.tag = {24U + pid, tag};
  row.message = {25U + pid + tag, static_cast<uint32_t>(i_message.size())};
  return row;
}

// A copy of these rows, all at hand, as i_as says.
CopyStarted copying(const std::vector<Row>& i_rows, const CopyAs i_as) {
  CopyStarted started{.from = PANEL_LOG, .as = i_as};
  for (size_t index = 0U; index < i_rows.size(); ++index) {
    started.rows.emplace(index, i_rows[index]);
  }
  started.files = {"main.log", "crash.log"};
  return started;
}

TEST_CASE("Lines all at hand are copied at once, in row order") {
  CopyState state;
  const auto out = apply(
      state,
      CopyStarted{.from = PANEL_LOG, .rows = atHand({{9U, "b"}, {2U, "a"}})});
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
      apply(state, CopyStarted{.from = PANEL_LOG, .missing = {{0U, 1U}}});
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

TEST_CASE("A field is copied one value a line, repeats and all") {
  const std::vector<Row> lines = {logcat(1U, "12", "Wifi", "up"),
                                  logcat(0U, "12", "Wifi", "down"),
                                  rows({"not logcat"}).front()};
  CopyState state;
  REQUIRE(textOf(apply(state, copying(lines, {COPY_FIELD_TAG}))) ==
          "Wifi\nWifi\n");
  REQUIRE(textOf(apply(state, copying(lines, {COPY_FIELD_MESSAGE}))) ==
          "up\ndown\nnot logcat");
  REQUIRE(textOf(apply(state, copying(lines, {COPY_FIELD_FILE}))) ==
          "crash.log\nmain.log\nmain.log");
  REQUIRE(textOf(apply(state, copying(lines, {COPY_FIELD_TIME}))) ==
          "11-29 09:21:04.101\n11-29 09:21:04.101\n");
  REQUIRE(textOf(apply(state, copying(lines, {COPY_FIELD_LEVEL}))) == "W\nW\n");
  const auto* const done = std::get_if<CopyDone>(&state.phase);
  REQUIRE(done != nullptr);
  REQUIRE(done->valueCount == 3U);
  REQUIRE(done->as == CopyAs{COPY_FIELD_LEVEL});
}

TEST_CASE("A filter takes each value once, escaped, and leaves out none") {
  const std::vector<Row> lines = {logcat(0U, "12", "Wifi", "a (b) c.d"),
                                  logcat(0U, "345", "Net", "a (b) c.d"),
                                  logcat(0U, "12", "Wifi", "x|y"),
                                  rows({"not logcat"}).front()};
  CopyState state;
  REQUIRE(textOf(apply(state, copying(lines, {COPY_FIELD_TAG, true}))) ==
          "(Wifi)|(Net)");
  REQUIRE(std::get<CopyDone>(state.phase).valueCount == 2U);
  REQUIRE(textOf(apply(state, copying(lines, {COPY_FIELD_PID, true}))) ==
          "(12)|(345)");
  REQUIRE(textOf(apply(state, copying(lines, {COPY_FIELD_MESSAGE, true}))) ==
          "(a \\(b\\) c\\.d)|(x\\|y)|(not logcat)");
}

TEST_CASE("Every character RE2 gives a meaning to is escaped") {
  REQUIRE(CopyText::escaped("\\.+*?()|[]{}^$ a-z") ==
          "\\\\\\.\\+\\*\\?\\(\\)\\|\\[\\]\\{\\}\\^\\$ a-z");
}

TEST_CASE("A filter of lines that lack the field leaves the clipboard be") {
  CopyState state;
  const auto out =
      apply(state, copying(rows({"a", "b"}), {COPY_FIELD_TAG, true}));
  REQUIRE(out.empty());
  const auto* const done = std::get_if<CopyDone>(&state.phase);
  REQUIRE(done != nullptr);
  REQUIRE(done->valueCount == 0U);
  REQUIRE(done->lineCount == 2U);
}

TEST_CASE("Rows that arrive are copied as the copy asked") {
  CopyState state;
  CopyStarted started = withGaps();
  started.as = {COPY_FIELD_PID, true};
  const auto asked = apply(state, started);
  const FetchCopy& fetch = std::get<CopyRowsWanted>(asked.front()).fetch;
  const auto out = apply(
      state, CopyArrived{fetch.ticket,
                         {logcat(0U, "5", "T", "m"), logcat(0U, "6", "T", "m"),
                          logcat(0U, "5", "T", "m")}});
  REQUIRE(textOf(out) == "(5)|(6)");
}

TEST_CASE("Copying no rows does nothing") {
  CopyState state;
  REQUIRE(apply(state, CopyStarted{}).empty());
  REQUIRE(std::holds_alternative<CopyIdle>(state.phase));
}

}  // namespace
}  // namespace iv::logcat
