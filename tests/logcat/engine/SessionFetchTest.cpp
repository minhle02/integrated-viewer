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

RowsReady onlyAnswer(const SessionHarness& i_harness) {
  const std::vector<RowsReady> answers = answersOf(i_harness.events());
  REQUIRE(answers.size() == 1U);
  return answers.front();
}

// ThreeFiles loaded to the end.
class Loaded {
 public:
  Loaded() : m_harness(m_data.files(), m_executor) {
    m_harness.open(ThreeFiles::paths());
    m_harness.runToEnd();
  }

  ThreeFiles& data() { return m_data; }
  SessionHarness& harness() { return m_harness; }

  // The answer to one fetch.
  RowsReady fetch(const FetchRows& i_request) {
    const size_t before = answersOf(m_harness.events()).size();
    m_harness.fetch(i_request);
    m_harness.runToEnd();
    const std::vector<RowsReady> answers = answersOf(m_harness.events());
    REQUIRE(answers.size() == before + 1U);
    return answers.back();
  }

 private:
  ThreeFiles m_data;
  ManualExecutor m_executor;
  SessionHarness m_harness;
};

TEST_CASE("Session gives every row with its content") {
  Loaded loaded;
  const std::vector<ExpectedRow> expected = rowsOf(loaded.data());
  const auto count = static_cast<uint32_t>(expected.size());

  const RowsReady all = loaded.fetch(FetchRows{uint64_t{0}, count});

  CHECK(all.run == 1U);
  CHECK(all.firstRow == 0U);
  CHECK(all.rowCount == expected.size());
  CHECK_FALSE(all.anchorRow.has_value());
  REQUIRE(all.rows.size() == expected.size());
  checkContent(all, expected);
}

TEST_CASE("Session gives a window of rows from anywhere") {
  Loaded loaded;
  const std::vector<ExpectedRow> expected = rowsOf(loaded.data());

  // Windows of ten, crossing blocks and files.
  for (uint64_t first = 0U; first + 10U <= expected.size(); first += 3U) {
    const RowsReady window = loaded.fetch(FetchRows{first, 10U});
    CHECK(window.firstRow == first);
    REQUIRE(window.rows.size() == 10U);
    checkContent(window, expected);
  }
}

TEST_CASE("Session gives the last page for a row past the end") {
  Loaded loaded;
  const std::vector<ExpectedRow> expected = rowsOf(loaded.data());

  const RowsReady past = loaded.fetch(FetchRows{uint64_t{100000}, 5U});
  const RowsReady pastByOne =
      loaded.fetch(FetchRows{uint64_t{expected.size()}, 5U});
  const RowsReady large = loaded.fetch(FetchRows{uint64_t{100000}, 10000U});
  const RowsReady atEnd =
      loaded.fetch(FetchRows{uint64_t{expected.size() - 2U}, 5U});

  CHECK(past.firstRow == expected.size() - 5U);
  CHECK(past.rows.size() == 5U);
  CHECK(pastByOne.firstRow == past.firstRow);
  CHECK(large.firstRow == 0U);
  CHECK(large.rows.size() == expected.size());
  CHECK(atEnd.firstRow == expected.size() - 2U);
  CHECK(atEnd.rows.size() == 2U);  // not moved back: it starts within range
  checkContent(past, expected);
  checkContent(atEnd, expected);
}

TEST_CASE("Session gives no rows when there are none") {
  MemoryFileSystem files;
  files.add("empty", "");
  ManualExecutor executor;
  SessionHarness harness(files, executor);

  harness.fetch(FetchRows{uint64_t{0}, 10U});  // nothing open yet
  harness.runToEnd();
  harness.fetch(FetchRows{LineId{0U, 3U}, 10U});
  harness.runToEnd();
  harness.open({"empty"});
  harness.runToEnd();
  harness.fetch(FetchRows{uint64_t{5}, 10U});
  harness.runToEnd();

  const std::vector<RowsReady> answers = answersOf(harness.events());
  REQUIRE(answers.size() == 3U);
  for (const RowsReady& answer : answers) {
    CHECK(answer.rowCount == 0U);
    CHECK(answer.rows.empty());
    CHECK_FALSE(answer.anchorRow.has_value());
  }
}

TEST_CASE("Session gives correct rows while loading, in any task order") {
  const uint32_t seed = GENERATE(range(0U, 100U));
  CAPTURE(seed);
  std::mt19937 random(seed);
  ThreeFiles data;
  const std::vector<ExpectedRow> expected = rowsOf(data);
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);
  const auto pick = [&random](const size_t i_count) {
    return static_cast<size_t>(random()) % i_count;
  };

  harness.open(ThreeFiles::paths());
  do {
    if (random() % 3U == 0U) {
      harness.fetch(FetchRows{uint64_t{random() % 140U}, 8U});
    }
  } while (harness.step(pick));

  const std::vector<RowsReady> answers = answersOf(harness.events());
  REQUIRE_FALSE(answers.empty());
  for (const RowsReady& answer : answers) {
    checkContent(answer, expected);
  }
  CHECK(outcomeOf(harness.events(), 1U).errors.empty());
}

TEST_CASE("Session answers only the newest fetch that is waiting") {
  Loaded loaded;
  SessionHarness& harness = loaded.harness();

  harness.fetch(FetchRows{uint64_t{1}, 1U});  // starts being read at once
  harness.fetch(FetchRows{uint64_t{2}, 1U});  // replaced by the next two
  harness.fetch(FetchRows{uint64_t{3}, 1U});
  harness.fetch(FetchRows{uint64_t{4}, 1U});
  harness.runToEnd();

  const std::vector<RowsReady> answers = answersOf(harness.events());
  REQUIRE(answers.size() == 2U);
  CHECK(answers[0].firstRow == 1U);
  CHECK(answers[1].firstRow == 4U);
}

TEST_CASE("Session says which fetch it answers") {
  Loaded loaded;
  SessionHarness& harness = loaded.harness();

  harness.fetch(FetchRows{uint64_t{1}, 1U, 11U});
  harness.fetch(FetchRows{uint64_t{2}, 1U, 12U});  // replaced while it waits
  harness.fetch(FetchRows{LineId{0U, 8U}, 1U, 13U});
  harness.runToEnd();

  const std::vector<RowsReady> answers = answersOf(harness.events());
  REQUIRE(answers.size() == 2U);
  CHECK(answers[0].ticket == 11U);
  CHECK(answers[1].ticket == 13U);
}

TEST_CASE("Session starts at the line asked for, or the next visible one") {
  Loaded loaded;
  const std::vector<ExpectedRow> expected = rowsOf(loaded.data());

  // Line 7 is not logcat, but shown all the same: it is a row of its own.
  const RowsReady visible = loaded.fetch(FetchRows{LineId{0U, 8U}, 3U});
  const RowsReady marker = loaded.fetch(FetchRows{LineId{0U, 7U}, 3U});
  const RowsReady lastFile = loaded.fetch(FetchRows{LineId{2U, 1U}, 3U});

  REQUIRE(visible.rows.size() == 3U);
  CHECK(visible.rows[0].id.line == 8U);
  CHECK(visible.anchorRow == std::optional<uint64_t>(visible.firstRow));
  REQUIRE_FALSE(marker.rows.empty());
  CHECK(marker.rows[0].id.line == 7U);
  CHECK(marker.firstRow + 1U == visible.firstRow);
  CHECK(marker.anchorRow == std::optional<uint64_t>(marker.firstRow));
  REQUIRE_FALSE(lastFile.rows.empty());
  CHECK(lastFile.rows[0].id.segment == 2U);
  CHECK(lastFile.rows[0].id.line == 1U);
  checkContent(lastFile, expected);
}

TEST_CASE("Session answers for a line as soon as it is loaded") {
  ThreeFiles data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);
  harness.open(ThreeFiles::paths());
  harness.fetch(FetchRows{LineId{0U, 30U}, 3U});
  CHECK(answersOf(harness.events()).empty());

  harness.runToEnd();

  const RowsReady answer = onlyAnswer(harness);
  REQUIRE(answer.rows.size() == 3U);
  CHECK(answer.rows[0].id.segment == 0U);
  CHECK(answer.rows[0].id.line == 30U);
  CHECK(answer.anchorRow == std::optional<uint64_t>(answer.firstRow));
  checkContent(answer, rowsOf(data));
  // Long before the load ends.
  const std::vector<Event>& events = harness.events();
  const auto answered = std::ranges::find_if(events, [](const Event& i_event) {
    return std::holds_alternative<RowsReady>(i_event);
  });
  const auto finished = std::ranges::find_if(events, [](const Event& i_event) {
    return std::holds_alternative<LoadFinished>(i_event);
  });
  CHECK(answered < finished);
  CHECK(answer.rowCount < rowsOf(data).size());
}

TEST_CASE("Session answers with the last page for a line that never comes") {
  ThreeFiles data;
  const std::vector<ExpectedRow> expected = rowsOf(data);
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);
  const LineId missing =
      GENERATE(LineId{0U, 100000U}, LineId{2U, 100000U}, LineId{9U, 0U});
  CAPTURE(missing.segment, missing.line);

  harness.open(ThreeFiles::paths());
  harness.fetch(FetchRows{missing, 4U});
  harness.runToEnd();

  const RowsReady answer = onlyAnswer(harness);
  CHECK_FALSE(answer.anchorRow.has_value());
  CHECK(answer.rows.size() == 4U);
  checkContent(answer, expected);
}

TEST_CASE("Session serves rows after a load has failed") {
  const LogFile log = makeLog("log", 100U);
  ThrowingFileSystem files(log.content);
  ManualExecutor executor;
  SessionHarness harness(files, executor);
  harness.open({"a"});
  // Waits for a line past where the load will fail.
  harness.fetch(FetchRows{LineId{0U, 90U}, 2U});

  harness.runToEnd();
  harness.fetch(FetchRows{uint64_t{0}, 2U});
  harness.runToEnd();

  const std::vector<RowsReady> answers = answersOf(harness.events());
  REQUIRE(answers.size() == 2U);
  CHECK(answers[0].rows.size() == 2U);
  CHECK_FALSE(answers[0].anchorRow.has_value());
  REQUIRE(answers[1].rows.size() == 2U);
  // Line 0 is the marker, which is a row too.
  const Row& marker = answers[1].rows[0];
  CHECK(RowText::of(marker, marker.message) == MARKER_LINE);
  const Row& row = answers[1].rows[1];
  CHECK(RowText::of(row, row.message) == "log 1");
}

TEST_CASE("Session does not answer a fetch of a load that was replaced") {
  Loaded loaded;
  SessionHarness& harness = loaded.harness();
  harness.fetch(FetchRows{uint64_t{0}, 3U});
  harness.fetch(FetchRows{uint64_t{5}, 3U});  // waiting

  harness.open({"last"});
  harness.runToEnd();

  CHECK(answersOf(harness.events()).empty());
}

TEST_CASE("Session counts line numbers over the files it could read") {
  ThreeFiles data;
  std::vector<ExpectedRow> expected;
  append(expected, 1U, "first", data.first(), 0U);
  append(expected, 3U, "last", data.last(), data.first().lineCount);
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);

  harness.open({"gone", "first", "gone", "last"});
  harness.runToEnd();
  harness.fetch(FetchRows{uint64_t{0}, static_cast<uint32_t>(expected.size())});
  harness.runToEnd();

  const RowsReady answer = onlyAnswer(harness);
  REQUIRE(answer.rows.size() == expected.size());
  checkContent(answer, expected);
}

TEST_CASE("Session reports a file that cannot be read for a fetch") {
  Loaded loaded;
  const std::vector<ExpectedRow> expected = rowsOf(loaded.data());
  const auto count = static_cast<uint32_t>(expected.size());
  // The last file loses its content after the load.
  loaded.data().files().add("last", "");

  const RowsReady answer = loaded.fetch(FetchRows{uint64_t{0}, count});

  const Outcome outcome = outcomeOf(loaded.harness().events(), 1U);
  REQUIRE(outcome.errors.size() == 1U);
  CHECK(outcome.errors[0].fileIndex == std::optional<uint32_t>(2U));
  CHECK(outcome.errors[0].error.code == base::ERROR_CODE_IO);
  CHECK(answer.rows.size() == loaded.data().first().rowCount);
  checkContent(answer, expected);
  // The next fetch is still served.
  CHECK(loaded.fetch(FetchRows{uint64_t{0}, 3U}).rows.size() == 3U);
}

// The copy answers among the events.
std::vector<CopyReady> copiesOf(const std::vector<Event>& i_events) {
  std::vector<CopyReady> copies;
  for (const Event& event : i_events) {
    if (const auto* const copy = std::get_if<CopyReady>(&event)) {
      copies.push_back(*copy);
    }
  }
  return copies;
}

std::vector<std::string> linesOf(const std::vector<Row>& i_rows) {
  std::vector<std::string> lines;
  lines.reserve(i_rows.size());
  for (const Row& row : i_rows) {
    lines.push_back(row.line);
  }
  return lines;
}

TEST_CASE("Session reads the rows of a copy, whatever else is fetched") {
  Loaded loaded;
  SessionHarness& harness = loaded.harness();
  const auto count = static_cast<uint32_t>(rowsOf(loaded.data()).size());
  const std::vector<std::string> all =
      linesOf(loaded.fetch(FetchRows{uint64_t{0}, count}).rows);
  const size_t before = answersOf(harness.events()).size();

  harness.fetch(FetchRows{uint64_t{0}, 1U});  // being read
  harness.copy(FetchCopy{PANEL_LOG, {{2U, 3U}, {20U, 2U}}, 5U});
  harness.fetch(FetchRows{uint64_t{1}, 1U});  // would replace a fetch
  harness.fetch(FetchRows{uint64_t{7}, 1U});
  harness.runToEnd();

  const std::vector<CopyReady> copies = copiesOf(harness.events());
  REQUIRE(copies.size() == 1U);
  CHECK(copies.front().run == 1U);
  CHECK(copies.front().ticket == 5U);
  CHECK(linesOf(copies.front().rows) ==
        std::vector<std::string>{all[2], all[3], all[4], all[20], all[21]});
  CHECK(answersOf(harness.events()).size() == before + 2U);
}

TEST_CASE("Session leaves out the rows of a copy that are not there") {
  Loaded loaded;
  SessionHarness& harness = loaded.harness();
  const uint64_t count = rowsOf(loaded.data()).size();

  harness.copy(FetchCopy{PANEL_LOG, {{count - 2U, 5U}}, 1U});
  harness.runToEnd();

  const std::vector<CopyReady> copies = copiesOf(harness.events());
  REQUIRE(copies.size() == 1U);
  CHECK(copies.front().rows.size() == 2U);
}

}  // namespace
}  // namespace iv::logcat
