#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <cstddef>
#include <cstdint>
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
FilterSet someFilters() {
  return FilterSet{{onMessage(1U, FILTER_KIND_POSITIVE, "^first "),
                    onMessage(2U, FILTER_KIND_POSITIVE, "^last 1"),
                    onMessage(3U, FILTER_KIND_NEGATIVE, "[05]$")},
                   {}};
}

// The same, worked out by hand from all the rows.
std::vector<ExpectedRow> filteredRowsOf(const ThreeFiles& i_data) {
  std::vector<ExpectedRow> rows = rowsOf(i_data);
  std::erase_if(rows, [](const ExpectedRow& i_row) {
    const bool first = i_row.segment == 0U;
    const bool lastWanted = std::to_string(i_row.line).starts_with('1');
    return !(first || lastWanted) || i_row.line % 5U == 0U;
  });
  return rows;
}

// Every row of what is open, fetched after the load.
RowsReady everyRow(SessionHarness& o_harness) {
  const size_t before = answersOf(o_harness.events()).size();
  o_harness.fetch(FetchRows{uint64_t{0}, 10000U});
  o_harness.runToEnd();
  const std::vector<RowsReady> answers = answersOf(o_harness.events());
  REQUIRE(answers.size() == before + 1U);
  return answers.back();
}

void checkFiltered(SessionHarness& o_harness, const ThreeFiles& i_data,
                   const uint64_t i_run) {
  const std::vector<ExpectedRow> expected = filteredRowsOf(i_data);
  const Outcome outcome = outcomeOf(o_harness.events(), i_run);
  CHECK(outcome.errors.empty());
  CHECK(outcome.finishedCount == 1U);
  CHECK(lastRowCount(outcome) == expected.size());
  // Hidden lines are still counted.
  REQUIRE_FALSE(outcome.progress.empty());
  CHECK(outcome.progress.back().lineCount == i_data.lineCount());

  const RowsReady rows = everyRow(o_harness);
  CHECK(rows.run == i_run);
  REQUIRE(rows.rows.size() == expected.size());
  checkContent(rows, expected);
}

TEST_CASE("Session shows only the rows the filters keep") {
  ThreeFiles data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);
  REQUIRE(filteredRowsOf(data).size() > 40U);

  harness.setFilters(someFilters());
  CHECK(harness.events().empty());  // nothing is open yet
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

TEST_CASE("Session reads again when the filters change, at any moment") {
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

  const auto isNewer = [](const Event& i_event) {
    return runOf(i_event) == 2U;
  };
  const auto firstNewer = std::ranges::find_if(harness.events(), isNewer);
  CHECK(std::all_of(firstNewer, harness.events().end(), isNewer));
  checkFiltered(harness, data, 2U);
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
  // And an empty set shows everything again.
  harness.setFilters(FilterSet{});
  harness.runToEnd();
  CHECK(everyRow(harness).rows.size() == data.rowCount());
}

// A color filter on the lines numbered 1 or 1x, and a positive one on all rows.
FilterSet marking(const FilterId i_color) {
  return FilterSet{{onMessage(i_color, FILTER_KIND_COLOR, " 1[0-9]?$"),
                    onMessage(8U, FILTER_KIND_POSITIVE, " ")},
                   {}};
}

void checkMarked(const RowsReady& i_ready, const ThreeFiles& i_data,
                 const FilterId i_color) {
  // Color filters hide nothing: every row is still there.
  REQUIRE(i_ready.rows.size() == i_data.rowCount());
  checkContent(i_ready, rowsOf(i_data));
  size_t colored = 0U;
  for (const Row& row : i_ready.rows) {
    CAPTURE(row.id.segment, row.id.line);
    const bool wanted =
        std::to_string(row.id.line).starts_with('1') && row.id.line < 20U;
    colored += wanted ? 1U : 0U;
    CHECK(row.matchingFilters == (wanted ? std::vector<FilterId>{i_color, 8U}
                                         : std::vector<FilterId>{8U}));
  }
  CHECK(colored > 0U);
}

TEST_CASE("Session says which filters match each row it sends") {
  ThreeFiles data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);
  harness.setFilters(marking(3U));
  harness.open(ThreeFiles::paths());
  harness.runToEnd();

  checkMarked(everyRow(harness), data, 3U);
  // Also on a second read, and by the filters of a newer load.
  checkMarked(everyRow(harness), data, 3U);
  harness.setFilters(marking(4U));
  harness.runToEnd();
  checkMarked(everyRow(harness), data, 4U);
}

TEST_CASE("Session finishes a load whose filters hide everything") {
  ThreeFiles data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);

  harness.setFilters(
      FilterSet{{onMessage(1U, FILTER_KIND_POSITIVE, "no such text")}, {}});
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

  // Answered as soon as the line is loaded, with the rows there are by then.
  const std::vector<RowsReady> answers = answersOf(harness.events());
  REQUIRE(answers.size() == 1U);
  CHECK(answers[0].run == 2U);
  REQUIRE_FALSE(answers[0].rows.empty());
  CHECK(answers[0].rows[0].id.line == 41U);  // line 40 is hidden
  CHECK(answers[0].anchorRow == std::optional<uint64_t>(answers[0].firstRow));
  checkContent(answers[0], filteredRowsOf(data));

  // After the load, the same fetch has all its rows.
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
      SetFilters{{{onMessage(1U, FILTER_KIND_NEGATIVE, "(")}, {}}});
  harness.open(ThreeFiles::paths());
  harness.runToEnd();

  const Outcome outcome = outcomeOf(harness.events(), 1U);
  REQUIRE_FALSE(outcome.errors.empty());
  CHECK_FALSE(outcome.errors[0].fileIndex.has_value());
  CHECK(outcome.errors[0].error.code == base::ERROR_CODE_INVALID_ARGUMENT);
  CHECK(outcome.finishedCount == 0U);
}

}  // namespace
}  // namespace iv::logcat
