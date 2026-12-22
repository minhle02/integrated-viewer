#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "SessionHarness.h"
#include "iv/logcat/core/LogLineParser.h"
#include "iv/logcat/core/LogLineReconstructor.h"

namespace iv::logcat {
namespace {

// The line of a row of ThreeFiles, as written in its file.
std::string lineOf(const ExpectedRow& i_row) {
  // The marker is not logcat: its message is its whole line.
  return i_row.logcat ? "11-29 09:21:04.103  1  2 D Tag: " + i_row.message
                      : i_row.message;
}

using Wanted = std::function<bool(const std::string&)>;

bool endsInThree(const std::string& i_line) { return i_line.ends_with('3'); }

// The rows a search for i_wanted must find among the first i_covered.
std::vector<ExpectedRow> hitsAmong(std::vector<ExpectedRow> i_rows,
                                   const uint64_t i_covered,
                                   const Wanted& i_wanted) {
  REQUIRE(i_covered <= i_rows.size());
  i_rows.resize(static_cast<size_t>(i_covered));
  std::erase_if(i_rows, [&i_wanted](const ExpectedRow& i_row) {
    return !i_wanted(lineOf(i_row));
  });
  return i_rows;
}

// The rows of an answer must be the results at their place.
void checkAnswer(const RowsReady& i_ready,
                 const std::vector<ExpectedRow>& i_hits) {
  checkContent(i_ready, i_hits);
  for (const Row& row : i_ready.rows) {
    const std::string message(RowText::of(row, row.message));
    CHECK(row.line == (row.level == LOG_LEVEL_UNKNOWN
                           ? message
                           : "11-29 09:21:04.103  1  2 D Tag: " + message));
  }
}

// Every result, fetched after the search.
RowsReady everyResult(SessionHarness& o_harness, const Which i_which) {
  const size_t before = foundBy(o_harness.events(), i_which).answers.size();
  o_harness.fetchResults(FetchRows{uint64_t{0}, 10000U});
  o_harness.runToEnd();
  const Found found = foundBy(o_harness.events(), i_which);
  REQUIRE(found.answers.size() == before + 1U);
  return found.answers.back();
}

// A finished search of i_covered rows that must have found i_hits.
void checkSearch(SessionHarness& o_harness, const Which i_which,
                 const uint64_t i_covered,
                 const std::vector<ExpectedRow>& i_hits) {
  const RowsReady results = everyResult(o_harness, i_which);
  const Found found = foundBy(o_harness.events(), i_which);
  CHECK(found.errors.empty());
  CHECK(found.finishedCount == 1U);
  REQUIRE_FALSE(found.progress.empty());
  CHECK(found.progress.front().linesChecked == 0U);
  CHECK(found.progress.back().linesToCheck == i_covered);
  CHECK(found.progress.back().linesChecked == i_covered);
  CHECK(found.progress.back().rowCount == i_hits.size());
  CHECK(results.rowCount == i_hits.size());
  REQUIRE(results.rows.size() == i_hits.size());
  checkAnswer(results, i_hits);
}

struct Query {
  std::string pattern;
  bool ignoreCase;
  Wanted wanted;
};

// The lines whose search line holds i_text, which must outlive the result.
Wanted showing(const std::string_view i_text) {
  return [i_text](const std::string& i_line) {
    std::string row;
    LogLineReconstructor::build(LogLineParser::read(i_line), row);
    return row.find(i_text) != std::string::npos;
  };
}

// The lines that hold i_text, which must outlive the result.
Wanted holding(const std::string_view i_text) {
  return [i_text](const std::string& i_line) {
    return i_line.find(i_text) != std::string::npos;
  };
}

std::vector<Query> queries() {
  return {
      {"3$", false, endsInThree},
      // Across fields, and from the start of the line.
      {"D Tag last 1", false, showing("D Tag last 1")},
      {"^11-29 .*first 4", false, holding("first 4")},
      {"TAG LAST", true, showing("Tag last")},
      {"TAG LAST", false, showing("TAG LAST")},
      {"09:21", false, holding("09:21")},
      // The marker, which is not logcat, is searched as written too.
      {"beginning of main", false, holding("beginning of main")},
  };
}

TEST_CASE("Session finds the rows whose line holds a pattern") {
  const size_t number = GENERATE(range(size_t{0}, size_t{7}));
  const Query query = queries().at(number);
  CAPTURE(query.pattern, query.ignoreCase);
  ThreeFiles data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);
  harness.open(ThreeFiles::paths());
  harness.runToEnd();

  harness.search(query.pattern, query.ignoreCase);
  harness.runToEnd();

  checkSearch(harness, {1U, PANEL_SEARCH, 1U}, data.rowCount(),
              hitsAmong(rowsOf(data), data.rowCount(), query.wanted));
}

TEST_CASE("Session covers the rows shown, whatever order tasks finish in") {
  const uint32_t seed = GENERATE(range(0U, 200U));
  CAPTURE(seed);
  std::mt19937 random(seed);
  ThreeFiles data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);
  const auto pick = [&random](const size_t i_count) {
    return static_cast<size_t>(random()) % i_count;
  };
  harness.open(ThreeFiles::paths());

  // Somewhere in the load, or after it.
  const uint32_t before = static_cast<uint32_t>(random() % 40U);
  for (uint32_t step = 0U; step < before; ++step) {
    harness.step(pick);
  }
  const Outcome load = outcomeOf(harness.events(), 1U);
  const uint64_t covered = lastRowCount(load);
  harness.search("3$");
  do {
    if (random() % 3U == 0U) {
      harness.fetchResults(FetchRows{uint64_t{random() % 12U}, 4U});
    }
  } while (harness.step(pick));

  const std::vector<ExpectedRow> hits =
      hitsAmong(rowsOf(data), covered, endsInThree);
  for (const RowsReady& answer :
       foundBy(harness.events(), {1U, PANEL_SEARCH, 1U}).answers) {
    checkAnswer(answer, hits);
  }
  checkSearch(harness, {1U, PANEL_SEARCH, 1U}, covered, hits);
  data.checkLoaded(outcomeOf(harness.events(), 1U));  // the load goes on
}

TEST_CASE("Session covers only the rows shown so far, with filters on") {
  const uint32_t seed = GENERATE(range(0U, 100U));
  CAPTURE(seed);
  std::mt19937 random(seed);
  ThreeFiles data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);
  const auto pick = [&random](const size_t i_count) {
    return static_cast<size_t>(random()) % i_count;
  };
  Predicate fives;
  fives.message = TextMatch{"[05]$", false};
  harness.setFilters({Filter{1U, FILTER_KIND_NEGATIVE, true, fives}});
  harness.open(ThreeFiles::paths());

  // Somewhere in the load, or after it.
  const uint32_t before = static_cast<uint32_t>(random() % 40U);
  for (uint32_t step = 0U; step < before; ++step) {
    harness.step(pick);
  }
  const uint64_t covered = lastRowCount(outcomeOf(harness.events(), 1U));
  harness.search("3$");
  while (harness.step(pick)) {
  }

  std::vector<ExpectedRow> shown = rowsOf(data);
  std::erase_if(shown, [](const ExpectedRow& i_row) {
    return i_row.logcat && i_row.line % 5U == 0U;
  });
  checkSearch(harness, {1U, PANEL_SEARCH, 1U}, covered,
              hitsAmong(shown, covered, endsInThree));
}

TEST_CASE("Session says which fetch of results it answers") {
  ThreeFiles data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);
  harness.open(ThreeFiles::paths());
  harness.runToEnd();
  harness.search("3$");
  harness.runToEnd();
  harness.fetchResults(FetchRows{uint64_t{0}, 2U, 21U});
  harness.runToEnd();

  const auto* const answer = std::get_if<RowsReady>(&harness.events().back());
  REQUIRE(answer != nullptr);
  CHECK(answer->ticket == 21U);
}

TEST_CASE("Session drops a search that is replaced, at any moment") {
  const uint32_t stepCount = GENERATE(range(0U, 30U));
  const uint32_t how = GENERATE(range(0U, 4U));
  CAPTURE(stepCount, how);
  ThreeFiles data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);
  harness.open(ThreeFiles::paths());
  harness.runToEnd();
  harness.search("3$");
  harness.fetchResults(FetchRows{LineId{2U, 40U}, 4U});
  for (uint32_t step = 0U; step < stepCount; ++step) {
    harness.step(oldest);
  }

  const size_t eventsBefore = harness.events().size();
  if (how == 0U) {
    harness.search("4$");
  } else if (how == 1U) {
    harness.clearSearch();
  } else if (how == 2U) {
    harness.setFilters({});
  } else {
    harness.open(ThreeFiles::paths());
  }
  harness.runToEnd();

  // Nothing more of the first view.
  const std::vector<Event> after(
      harness.events().begin() + static_cast<std::ptrdiff_t>(eventsBefore),
      harness.events().end());
  const Found old = foundBy(after, {1U, PANEL_SEARCH, 1U});
  CHECK(old.progress.empty());
  CHECK(old.answers.empty());
  CHECK(old.errors.empty());
  CHECK(old.finishedCount == 0U);
  if (how == 0U) {
    checkSearch(
        harness, {1U, PANEL_SEARCH, 2U}, data.rowCount(),
        hitsAmong(rowsOf(data), data.rowCount(), [](const std::string& i_line) {
          return i_line.ends_with('4');
        }));
  } else if (how == 1U) {
    // An empty layer lets every row through: the panel has the log's.
    CHECK(everyResult(harness, {1U, PANEL_SEARCH, 2U}).rowCount ==
          data.rowCount());
    CHECK(foundBy(harness.events(), {1U, PANEL_SEARCH, 2U}).finishedCount ==
          1U);
  } else if (how == 2U) {
    // New filters check the same lines again.
    checkSearch(harness, {1U, PANEL_SEARCH, 2U}, data.rowCount(),
                hitsAmong(rowsOf(data), data.rowCount(), endsInThree));
  } else {
    // A new run has no search.
    CHECK(everyResult(harness, {2U, PANEL_SEARCH, 0U}).rowCount ==
          data.rowCount());
  }
}

TEST_CASE("Session has no results without a search, or with nothing open") {
  ThreeFiles data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);

  harness.fetchResults(FetchRows{uint64_t{5}, 4U});
  harness.runToEnd();
  CHECK(everyResult(harness, {0U, PANEL_SEARCH, 0U}).rows.empty());

  harness.search("3$");
  harness.runToEnd();
  checkSearch(harness, {0U, PANEL_SEARCH, 1U}, 0U, {});
}

TEST_CASE("Session searches only the rows shown") {
  ThreeFiles data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);
  Predicate fives;
  fives.message = TextMatch{"[05]$", false};
  harness.setFilters({Filter{1U, FILTER_KIND_NEGATIVE, true, fives}});
  harness.open(ThreeFiles::paths());
  harness.runToEnd();

  harness.search(" 1");
  harness.runToEnd();

  std::vector<ExpectedRow> shown = rowsOf(data);
  std::erase_if(shown, [](const ExpectedRow& i_row) {
    return i_row.logcat && i_row.line % 5U == 0U;
  });
  const std::vector<ExpectedRow> hits =
      hitsAmong(shown, shown.size(), [](const std::string& i_line) {
        return i_line.find(" 1") != std::string::npos;
      });
  checkSearch(harness, {1U, PANEL_SEARCH, 1U}, shown.size(), hits);

  // Filters that hide everything leave a search nothing to do.
  Predicate all;
  all.message = TextMatch{".", false};
  harness.setFilters({Filter{1U, FILTER_KIND_NEGATIVE, true, all}});
  harness.runToEnd();
  harness.search(" 1");
  harness.runToEnd();
  checkSearch(harness, {1U, PANEL_SEARCH, 3U}, 0U, {});
}

TEST_CASE("Session answers a result fetch by line once the line is searched") {
  ThreeFiles data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);
  harness.open(ThreeFiles::paths());
  harness.runToEnd();

  harness.search("3$");
  harness.fetchResults(FetchRows{LineId{2U, 20U}, 2U});
  CHECK(foundBy(harness.events(), {1U, PANEL_SEARCH, 1U})
            .answers.empty());  // not there yet
  harness.runToEnd();

  const std::vector<RowsReady> answers =
      foundBy(harness.events(), {1U, PANEL_SEARCH, 1U}).answers;
  REQUIRE(answers.size() == 1U);
  REQUIRE_FALSE(answers[0].rows.empty());
  CHECK(answers[0].rows[0].id.segment == 2U);
  CHECK(answers[0].rows[0].id.line == 23U);  // the first result from line 20
  CHECK(answers[0].anchorRow == std::optional<uint64_t>(answers[0].firstRow));
}

TEST_CASE("Session goes on searching past a file that cannot be read") {
  // From the start of the first file, or after some of its blocks.
  const uint64_t offset = GENERATE(uint64_t{0}, uint64_t{1000});
  CAPTURE(offset);
  ThreeFiles data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);
  harness.open(ThreeFiles::paths());
  harness.runToEnd();
  data.files().failFrom("first", offset);

  harness.search("3$");
  harness.runToEnd();

  const Found found = foundBy(harness.events(), {1U, PANEL_SEARCH, 1U});
  REQUIRE(found.errors.size() == 1U);  // once, not once per block
  CHECK(found.errors[0].fileIndex == std::optional<uint32_t>(0U));
  CHECK(found.finishedCount == 1U);
  CHECK(found.progress.back().linesChecked == data.rowCount());
  // All hits of the last file, and those of the first read before it failed.
  const uint64_t inLast =
      hitsAmong(rowsOf(data), data.rowCount(), [](const std::string& i_line) {
        return i_line.ends_with('3') &&
               i_line.find("last") != std::string::npos;
      }).size();
  const uint64_t hitCount = found.progress.back().rowCount;
  CHECK(hitCount >= inLast);
  CHECK((offset == 0U) == (hitCount == inLast));
}

TEST_CASE("Session ends a search whose pattern cannot be compiled") {
  ThreeFiles data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);
  harness.open(ThreeFiles::paths());
  harness.runToEnd();

  // InputManager would reject this.
  harness.postUnchecked(
      SetLayer{LAYER_SEARCH, searchFor("("), LAYER_EXTENT_SHOWN});
  harness.runToEnd();

  const Found found = foundBy(harness.events(), {1U, PANEL_SEARCH, 1U});
  REQUIRE_FALSE(found.errors.empty());
  CHECK_FALSE(found.errors[0].fileIndex.has_value());
  CHECK(found.errors[0].error.code == base::ERROR_CODE_INVALID_ARGUMENT);
  CHECK(found.finishedCount == 0U);
  CHECK(everyResult(harness, {1U, PANEL_SEARCH, 1U}).rows.empty());
  // The log is not touched.
  CHECK(outcomeOf(harness.events(), 1U).errors.empty());
}

TEST_CASE("Session reads the rows of a copy of the search results") {
  ThreeFiles data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);
  harness.open(ThreeFiles::paths());
  harness.runToEnd();
  harness.search("3$");
  harness.runToEnd();
  const std::vector<Row> found =
      everyResult(harness, {1U, PANEL_SEARCH, 1U}).rows;
  REQUIRE(found.size() > 3U);

  harness.copy(FetchCopy{PANEL_SEARCH, {{0U, 1U}, {2U, 2U}}, 8U});
  harness.runToEnd();

  const auto* const copy = std::get_if<CopyReady>(&harness.events().back());
  REQUIRE(copy != nullptr);
  CHECK(copy->ticket == 8U);
  REQUIRE(copy->rows.size() == 3U);
  CHECK(copy->rows[0].line == found[0].line);
  CHECK(copy->rows[1].line == found[2].line);
  CHECK(copy->rows[2].line == found[3].line);
}

// The lines of the results, as "segment:line".
std::vector<std::string> placesOf(const std::vector<Row>& i_rows) {
  std::vector<std::string> places;
  places.reserve(i_rows.size());
  for (const Row& row : i_rows) {
    places.push_back(std::format("{}:{}", row.id.segment, row.id.line));
  }
  return places;
}

// ThreeBlocks with the first block in the log, and the load still going.
class MidLoad {
 public:
  MidLoad() : m_harness(m_data.files(), m_executor) {
    m_harness.open(ThreeBlocks::paths());
    // The first block has three rows, and none of the others is added yet.
    while (lastRowCount(outcomeOf(m_harness.events(), 1U)) < 3U) {
      REQUIRE(m_harness.step(oldest));
    }
  }

  SessionHarness& harness() { return m_harness; }

  // Runs tasks until the search of this view has finished.
  void untilSearchFinished(const uint64_t i_view) {
    while (
        foundBy(m_harness.events(), {1U, PANEL_SEARCH, i_view}).finishedCount ==
        0U) {
      REQUIRE(m_harness.step(oldest));
    }
  }

 private:
  ThreeBlocks m_data;
  ManualExecutor m_executor;
  SessionHarness m_harness;
};

TEST_CASE("Session searches only what the log had at Enter, while loading") {
  MidLoad load;
  SessionHarness& harness = load.harness();

  harness.search(" 1$");
  load.untilSearchFinished(1U);

  // The search is over, and the load is not.
  CHECK(outcomeOf(harness.events(), 1U).finishedCount == 0U);
  harness.runToEnd();
  const Outcome outcome = outcomeOf(harness.events(), 1U);
  CHECK(outcome.finishedCount == 1U);
  CHECK(lastRowCount(outcome) == 9U);

  // Only the first block was searched: the others hold hits it never found.
  const Found found = foundBy(harness.events(), {1U, PANEL_SEARCH, 1U});
  CHECK(found.finishedCount == 1U);
  CHECK(found.progress.back().linesToCheck == 3U);
  CHECK(found.progress.back().linesChecked == 3U);
  CHECK(found.progress.back().rowCount == 1U);
  CHECK(placesOf(everyResult(harness, {1U, PANEL_SEARCH, 1U}).rows) ==
        std::vector<std::string>{"0:1"});
}

TEST_CASE("Session searches again to catch up with what has loaded since") {
  MidLoad load;
  SessionHarness& harness = load.harness();
  harness.search(" 1$");
  harness.runToEnd();

  harness.search(" 1$");
  harness.runToEnd();

  // A new view, which covers all that there is now.
  const Found again = foundBy(harness.events(), {1U, PANEL_SEARCH, 2U});
  CHECK(again.finishedCount == 1U);
  CHECK(again.progress.back().linesToCheck == 9U);
  CHECK(placesOf(everyResult(harness, {1U, PANEL_SEARCH, 2U}).rows) ==
        std::vector<std::string>{"0:1", "1:1", "2:1"});
}

TEST_CASE("Session keeps what a search covers when a filter changes") {
  MidLoad load;
  SessionHarness& harness = load.harness();
  harness.search(" 1$");
  harness.runToEnd();

  // The log has the first row of the first block less. The search is redone.
  harness.setFilters(hidingMessage("a 0"));
  harness.runToEnd();

  const Found redone = foundBy(harness.events(), {1U, PANEL_SEARCH, 2U});
  CHECK(redone.finishedCount == 1U);
  CHECK(redone.progress.back().linesToCheck == 2U);  // not the other blocks
  CHECK(placesOf(everyResult(harness, {1U, PANEL_SEARCH, 2U}).rows) ==
        std::vector<std::string>{"0:1"});
}

TEST_CASE("Session searches again over the new rows when a filter changes") {
  ThreeFiles data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);
  harness.open(ThreeFiles::paths());
  harness.runToEnd();
  harness.search("3$");
  harness.runToEnd();

  // Rows numbered ...0 or ...5 go, none of which a search for 3 found.
  Predicate fives;
  fives.message = TextMatch{"[05]$", false};
  harness.setFilters({Filter{1U, FILTER_KIND_NEGATIVE, true, fives}});
  harness.runToEnd();

  std::vector<ExpectedRow> shown = rowsOf(data);
  std::erase_if(shown, [](const ExpectedRow& i_row) {
    return i_row.logcat && i_row.line % 5U == 0U;
  });
  // The log has them already, and the search is a new view of the same run.
  checkSearch(harness, {1U, PANEL_SEARCH, 2U}, shown.size(),
              hitsAmong(shown, shown.size(), endsInThree));
  // Filters that hide the hits take them out of the results.
  Predicate threes;
  threes.message = TextMatch{"3$", false};
  harness.setFilters({Filter{1U, FILTER_KIND_NEGATIVE, true, threes}});
  harness.runToEnd();
  CHECK(everyResult(harness, {1U, PANEL_SEARCH, 3U}).rowCount == 0U);
}

}  // namespace
}  // namespace iv::logcat
