#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <random>
#include <string>
#include <variant>
#include <vector>

#include "SessionHarness.h"

namespace iv::logcat {
namespace {

Filter onMessage(const FilterId i_id, const FilterKind i_kind,
                 const std::string& i_pattern) {
  Predicate when;
  when.message = TextMatch{i_pattern, false};
  return Filter{i_id, i_kind, true, when};
}

// Keeps all of the first file and the lines of the last one numbered 1 or 1x,
// then drops every line numbered ...0 or ...5.
std::vector<Filter> someFilters() {
  return {onMessage(1U, FILTER_KIND_POSITIVE, "^first "),
          onMessage(2U, FILTER_KIND_POSITIVE, "^last 1"),
          onMessage(3U, FILTER_KIND_NEGATIVE, "[05]$")};
}

// The same, worked out by hand from all the rows.
std::vector<ExpectedRow> filteredRowsOf(const ThreeFiles& i_data) {
  std::vector<ExpectedRow> rows = rowsOf(i_data);
  std::erase_if(rows, [](const ExpectedRow& i_row) {
    const bool first = i_row.segment == 0U;
    const bool lastWanted = std::to_string(i_row.line).starts_with('1');
    // The marker matches no positive filter, so the filters hide it.
    return !i_row.logcat || !(first || lastWanted) || i_row.line % 5U == 0U;
  });
  return rows;
}

// Every row of the log, fetched after the load.
RowsReady everyRow(SessionHarness& o_harness) {
  const size_t before = answersOf(o_harness.events()).size();
  o_harness.fetch(FetchRows{uint64_t{0}, 10000U});
  o_harness.runToEnd();
  const std::vector<RowsReady> answers = answersOf(o_harness.events());
  REQUIRE(answers.size() == before + 1U);
  return answers.back();
}

// The log of a run that shows the rows the filters keep, in the view it has.
void checkFiltered(SessionHarness& o_harness, const ThreeFiles& i_data,
                   const uint64_t i_run, const uint64_t i_view = 0U) {
  const std::vector<ExpectedRow> expected = filteredRowsOf(i_data);
  const Outcome outcome =
      outcomeOf(o_harness.events(), {i_run, PANEL_LOG, i_view});
  CHECK(outcome.errors.empty());
  CHECK(outcome.finishedCount == 1U);
  CHECK(lastRowCount(outcome) == expected.size());
  // Hidden lines are still counted.
  REQUIRE_FALSE(outcome.progress.empty());
  CHECK(outcome.progress.back().lineCount == i_data.lineCount());

  const RowsReady rows = everyRow(o_harness);
  CHECK(rows.run == i_run);
  CHECK(rows.view == i_view);
  REQUIRE(rows.rows.size() == expected.size());
  checkContent(rows, expected);
}

TEST_CASE("Session shows only the rows the filters keep") {
  ThreeFiles data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);
  REQUIRE(filteredRowsOf(data).size() > 40U);

  // Nothing is open yet: the layer is kept for the load, which no event tells
  // of, and the empty log starts again.
  harness.setFilters(someFilters());
  CHECK(outcomeOf(harness.events(), 0U).progress.empty());
  CHECK(foundBy(harness.events(), {0U, PANEL_LOG, 1U}).finishedCount == 1U);
  harness.open(ThreeFiles::paths());
  harness.runToEnd();

  checkFiltered(harness, data, 1U);
}

TEST_CASE("Session filters the same, whatever order the tasks finish in") {
  const uint32_t seed = GENERATE(range(0U, 100U));
  CAPTURE(seed);
  std::mt19937 random(seed);
  ThreeFiles data;
  const std::vector<ExpectedRow> expected = filteredRowsOf(data);
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);
  const auto pick = [&random](const size_t i_count) {
    return static_cast<size_t>(random()) % i_count;
  };

  harness.setFilters(someFilters());
  harness.open(ThreeFiles::paths());
  do {
    if (random() % 3U == 0U) {
      harness.fetch(FetchRows{uint64_t{random() % 80U}, 8U});
    }
  } while (harness.step(pick));

  for (const RowsReady& answer : answersOf(harness.events())) {
    checkContent(answer, expected);
  }
  checkFiltered(harness, data, 1U);
}

TEST_CASE("Session checks the load again in place when filters change") {
  const uint32_t stepCount = GENERATE(range(0U, 50U));
  CAPTURE(stepCount);
  ThreeFiles data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);
  harness.open(ThreeFiles::paths());
  for (uint32_t step = 0U; step < stepCount; ++step) {
    harness.step(oldest);
  }

  harness.setFilters(someFilters());
  harness.runToEnd();

  // No new load: nothing of another run, and what loads goes on.
  CHECK(std::ranges::all_of(harness.events(), [](const Event& i_event) {
    return runOf(i_event) <= 1U;
  }));
  const Outcome load = outcomeOf(harness.events(), 1U);
  CHECK(load.errors.empty());
  CHECK(load.finishedCount == 1U);
  CHECK(load.progress.back().lineCount == data.lineCount());
  checkOrdered(load);
  // The log is the filtered one, in the view the change gave it.
  checkFiltered(harness, data, 1U, 1U);
  CHECK(foundBy(harness.events(), {1U, PANEL_LOG, 1U}).finishedCount == 1U);
}

TEST_CASE("Session keeps the filters for later loads, also after a close") {
  ThreeFiles data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);
  harness.setFilters(someFilters());
  harness.open(ThreeFiles::paths());
  harness.runToEnd();

  harness.close();
  harness.runToEnd();
  harness.open(ThreeFiles::paths());
  harness.runToEnd();

  checkFiltered(harness, data, 3U);
  // And an empty layer shows everything again.
  harness.setFilters({});
  harness.runToEnd();
  CHECK(everyRow(harness).rows.size() == data.rowCount());
}

TEST_CASE("Session finishes a load whose filters hide everything") {
  ThreeFiles data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);

  harness.setFilters({onMessage(1U, FILTER_KIND_POSITIVE, "no such text")});
  harness.open(ThreeFiles::paths());
  harness.runToEnd();

  const Outcome outcome = outcomeOf(harness.events(), 1U);
  CHECK(outcome.finishedCount == 1U);
  CHECK(lastRowCount(outcome) == 0U);
  CHECK(everyRow(harness).rows.empty());
}

TEST_CASE("Session stays at a line when the filters change") {
  // A line that stays, and one that the new filters hide.
  const uint64_t line = GENERATE(uint64_t{41}, uint64_t{40});
  CAPTURE(line);
  ThreeFiles data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);
  harness.open(ThreeFiles::paths());
  harness.runToEnd();

  // As a UI would: the new filters, then the line it is looking at.
  harness.setFilters(someFilters());
  harness.fetch(FetchRows{LineId{0U, line}, 3U});
  harness.runToEnd();

  // Answered as soon as the line is checked, with the rows there are by then.
  const std::vector<RowsReady> answers = answersOf(harness.events());
  REQUIRE(answers.size() == 1U);
  CHECK(answers[0].run == 1U);
  CHECK(answers[0].view == 1U);
  REQUIRE_FALSE(answers[0].rows.empty());
  CHECK(answers[0].rows[0].id.line == 41U);  // line 40 is hidden
  CHECK(answers[0].anchorRow == std::optional<uint64_t>(answers[0].firstRow));
  checkContent(answers[0], filteredRowsOf(data));

  // Once the log is checked, the same fetch has all its rows.
  harness.fetch(FetchRows{LineId{0U, line}, 3U});
  harness.runToEnd();
  const std::vector<RowsReady> later = answersOf(harness.events());
  REQUIRE(later.size() == 2U);
  CHECK(later[1].rows.size() == 3U);
  CHECK(later[1].firstRow == answers[0].firstRow);
}

TEST_CASE("Session ends a load whose filters cannot be compiled") {
  ThreeFiles data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);

  // InputManager would reject these.
  harness.postUnchecked(
      SetLayer{LAYER_FILTERS, {onMessage(1U, FILTER_KIND_NEGATIVE, "(")}, {}});
  harness.open(ThreeFiles::paths());
  harness.runToEnd();

  const Outcome outcome = outcomeOf(harness.events(), 1U);
  REQUIRE_FALSE(outcome.errors.empty());
  CHECK_FALSE(outcome.errors[0].fileIndex.has_value());
  CHECK(outcome.errors[0].error.code == base::ERROR_CODE_INVALID_ARGUMENT);
  CHECK(outcome.finishedCount == 0U);
}

Filter onTag(const FilterId i_id, const std::string& i_pattern) {
  Predicate when;
  when.tag = TextMatch{i_pattern, false};
  return Filter{i_id, FILTER_KIND_POSITIVE, true, when};
}

std::vector<Filter> quickOn(const std::string& i_message) {
  Predicate when;
  when.message = TextMatch{i_message, false};
  return {Filter{0U, FILTER_KIND_POSITIVE, true, when}};
}

TEST_CASE("Session rereads only the blocks that have lines to check") {
  ThreeBlocks data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);
  harness.setFilters({onTag(1U, "Net")});
  harness.open(ThreeBlocks::paths());
  harness.runToEnd();
  REQUIRE(lastRowCount(outcomeOf(harness.events(), 1U)) == 6U);
  data.files().resetReadCounts();

  harness.setLayer(LAYER_QUICK, quickOn("1$"));
  harness.runToEnd();

  // The block that layer 1 empties is not read, though it is stale as well.
  CHECK(data.files().readCount("a") == 1U);
  CHECK(data.files().readCount("b") == 0U);
  CHECK(data.files().readCount("c") == 1U);
  CHECK(lastRowCount(outcomeOf(harness.events(), {1U, PANEL_LOG, 1U})) == 2U);
}

TEST_CASE("Session reads no block again when an empty layer changes") {
  ThreeBlocks data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);
  harness.open(ThreeBlocks::paths());
  harness.runToEnd();
  data.files().resetReadCounts();

  // Nothing is evaluated for a layer that is empty, now or before.
  harness.setLayer(LAYER_QUICK, {});
  harness.setLayer(LAYER_SEARCH, {});
  harness.runToEnd();

  CHECK(data.files().readCount("a") == 0U);
  CHECK(data.files().readCount("b") == 0U);
  CHECK(data.files().readCount("c") == 0U);
  CHECK(lastRowCount(outcomeOf(harness.events(), {1U, PANEL_LOG, 1U})) == 9U);
}

TEST_CASE("Session starts no load for a change of the quick filter") {
  ThreeFiles data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);
  harness.open(ThreeFiles::paths());
  harness.runToEnd();
  const size_t before = harness.events().size();

  harness.setLayer(LAYER_QUICK, quickOn("^first 1"));
  harness.runToEnd();

  const std::vector<Event> after(
      harness.events().begin() + static_cast<std::ptrdiff_t>(before),
      harness.events().end());
  for (const Event& event : after) {
    CHECK(runOf(event) == 1U);
    CHECK_FALSE(std::holds_alternative<LoadProgress>(event));
    CHECK_FALSE(std::holds_alternative<LoadFinished>(event));
  }
  // The log is a new view of the same run.
  const Found found = foundBy(after, {1U, PANEL_LOG, 1U});
  REQUIRE_FALSE(found.progress.empty());
  CHECK(found.progress.front().rowCount == 0U);
  CHECK(found.finishedCount == 1U);
  const RowsReady rows = everyRow(harness);
  CHECK(rows.view == 1U);
  // Lines "first 1" and "first 10" to "first 19" that parse.
  CHECK(rows.rowCount == 10U);
}

TEST_CASE("Session drops a recheck of layers that are replaced") {
  ThreeFiles data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);
  harness.open(ThreeFiles::paths());
  harness.runToEnd();

  // Two changes before any task of the first runs.
  harness.setLayer(LAYER_QUICK, quickOn("^first"));
  harness.setLayer(LAYER_QUICK, quickOn("^last 4"));
  harness.runToEnd();

  // Nothing of the first view but its start, and the rows are the second's.
  const Found first = foundBy(harness.events(), {1U, PANEL_LOG, 1U});
  CHECK(first.progress.size() == 1U);
  CHECK(first.finishedCount == 0U);
  const Found second = foundBy(harness.events(), {1U, PANEL_LOG, 2U});
  CHECK(second.finishedCount == 1U);
  const RowsReady rows = everyRow(harness);
  CHECK(rows.view == 2U);
  uint64_t expected = 0U;
  for (const ExpectedRow& row : rowsOf(data)) {
    expected += row.message.starts_with("last 4") ? 1U : 0U;
  }
  REQUIRE(expected > 0U);
  CHECK(rows.rowCount == expected);
  for (const Row& row : rows.rows) {
    CHECK(RowText::of(row, row.message).starts_with("last 4"));
  }
}

TEST_CASE("Session checks a block parsed with layers that have changed") {
  const uint32_t stepCount = GENERATE(range(1U, 12U));
  CAPTURE(stepCount);
  ThreeFiles data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);
  harness.open(ThreeFiles::paths());
  // Reads and parses are waiting now, some of them with the old layers.
  for (uint32_t step = 0U; step < stepCount; ++step) {
    harness.step(oldest);
  }
  REQUIRE(executor.waitingCount() > 0U);

  harness.setFilters(someFilters());
  harness.runToEnd();

  checkFiltered(harness, data, 1U, 1U);
  CHECK(foundBy(harness.events(), {1U, PANEL_LOG, 1U}).finishedCount == 1U);
}

TEST_CASE("Session numbers a view for each layer taken, also with no files") {
  ManualExecutor executor;
  MemoryFileSystem files;
  SessionHarness harness(files, executor);

  harness.setLayer(LAYER_SEARCH, searchFor("a"), LAYER_EXTENT_SHOWN);
  harness.setLayer(LAYER_QUICK, quickOn("a"));
  harness.setLayer(LAYER_FILTERS, someFilters());

  // The search view is one higher for each of the three, the log's for two.
  CHECK(foundBy(harness.events(), {0U, PANEL_SEARCH, 3U}).finishedCount == 1U);
  CHECK(foundBy(harness.events(), {0U, PANEL_LOG, 2U}).finishedCount == 1U);
  CHECK(foundBy(harness.events(), {0U, PANEL_LOG, 3U}).progress.empty());
}

}  // namespace
}  // namespace iv::logcat
