// The time filter of a session: the layer below the filter list.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "MemoryCacheStore.h"
#include "SessionHarness.h"

namespace iv::logcat {
namespace {

constexpr uint32_t LINES = 600U;

// One line a minute from 11-20 20:00, so that it goes over midnight, with a
// marker at times. Line 300 is early: the clock jumped.
std::string timedLog() {
  std::string text;
  for (uint32_t line = 0U; line < LINES; ++line) {
    if (line % 50U == 7U) {
      text += "--------- beginning of main\n";
      continue;
    }
    const uint32_t minute = line == 300U ? 20U * 60U : 20U * 60U + line;
    text += std::format("11-{} {:02}:{:02}:00.000  1  2 {} Tag: line {}\n",
                        20U + minute / 1440U, minute / 60U % 24U, minute % 60U,
                        line % 2U == 0U ? 'D' : 'E', line);
  }
  return text;
}

std::vector<Filter> between(const std::optional<TimePoint>& i_from,
                            const std::optional<TimePoint>& i_to) {
  Predicate when;
  when.time = TimeLimits{i_from, i_to};
  return {Filter{0U, FILTER_KIND_POSITIVE, true, when}};
}

TimePoint point(const uint32_t i_day, const int32_t i_minutes) {
  return TimePoint{0U, i_day, i_minutes * 60'000};
}

// The line numbers of the log panel.
std::vector<uint64_t> shown(SessionHarness& o_harness) {
  const size_t before = answersOf(o_harness.events()).size();
  o_harness.fetch(FetchRows{uint64_t{0}, 10000U});
  o_harness.runToEnd();
  const std::vector<RowsReady> answers = answersOf(o_harness.events());
  REQUIRE(answers.size() == before + 1U);
  std::vector<uint64_t> lines;
  for (const Row& row : answers.back().rows) {
    lines.push_back(row.lineNumber);
  }
  return lines;
}

// 11-20 23:50 to 11-21 00:10, worked out by hand: no marker is in it.
std::vector<uint64_t> aroundMidnight() {
  std::vector<uint64_t> lines;
  for (uint64_t line = 230U; line <= 250U; ++line) {
    lines.push_back(line);
  }
  return lines;
}

uint32_t stepsToEnd(SessionHarness& o_harness) {
  uint32_t steps = 0U;
  while (o_harness.step(oldest)) {
    ++steps;
  }
  return steps;
}

class TimedLog {
 public:
  explicit TimedLog(const bool i_cached) {
    m_files.add("log", timedLog());
    if (i_cached) {
      SessionHarness building(m_files, m_executor, &m_caches);
      building.open({"log"});
      building.runToEnd();
    }
    m_harness = std::make_unique<SessionHarness>(
        m_files, m_executor, i_cached ? &m_caches : nullptr);
    m_harness->open({"log"});
  }

  SessionHarness& harness() { return *m_harness; }

 private:
  MemoryFileSystem m_files;
  MemoryCacheStore m_caches;
  ManualExecutor m_executor;
  std::unique_ptr<SessionHarness> m_harness;
};

}  // namespace

TEST_CASE("Time filter: shows the lines between its limits") {
  TimedLog log(GENERATE(false, true));
  SessionHarness& harness = log.harness();
  const bool duringLoad = GENERATE(false, true);
  if (!duringLoad) {
    harness.runToEnd();
  }
  harness.setLayer(LAYER_TIME, between(point(1120U, 1430), point(1121U, 10)));
  harness.runToEnd();
  CHECK(shown(harness) == aroundMidnight());

  // The clock jumped at line 300, which is on the first day.
  harness.setLayer(LAYER_TIME, between(std::nullopt, point(1120U, 1201)));
  harness.runToEnd();
  CHECK(shown(harness) == std::vector<uint64_t>{0U, 1U, 300U});

  // With no limits, every line is back, also those that are not logcat.
  harness.setLayer(LAYER_TIME, {});
  harness.runToEnd();
  CHECK(shown(harness).size() == LINES);
}

TEST_CASE("Time filter: the other layers work on the lines it lets through") {
  TimedLog log(GENERATE(false, true));
  SessionHarness& harness = log.harness();
  harness.runToEnd();
  harness.setLayer(LAYER_TIME, between(point(1120U, 1430), point(1121U, 10)));
  Predicate errors;
  errors.levels = 1U << LOG_LEVEL_ERROR;
  harness.setLayer(LAYER_QUICK,
                   {Filter{0U, FILTER_KIND_POSITIVE, true, errors}});
  harness.setFilters(hidingMessage("line 23"));
  harness.runToEnd();
  CHECK(shown(harness) == std::vector<uint64_t>{241U, 243U, 245U, 247U, 249U});

  harness.setLayer(LAYER_TIME, {});
  harness.runToEnd();
  for (const uint64_t line : shown(harness)) {
    CHECK(line % 2U == 1U);
  }
}

TEST_CASE("Time filter: blocks that their times decide are not read") {
  TimedLog log(GENERATE(false, true));
  SessionHarness& harness = log.harness();
  harness.runToEnd();
  const uint32_t whole = [&harness] {
    harness.setFilters(hidingMessage("nothing has this"));
    return stepsToEnd(harness);
  }();
  harness.setFilters({});
  CHECK(stepsToEnd(harness) == 0U);

  harness.setLayer(LAYER_TIME, between(point(1120U, 1430), point(1121U, 10)));
  const uint32_t part = stepsToEnd(harness);
  CHECK(part > 0U);
  CHECK(part * 10U < whole);

  // To take the filter away needs no line, and neither does one that is
  // outside the log.
  harness.setLayer(LAYER_TIME, {});
  CHECK(stepsToEnd(harness) == 0U);
  harness.setLayer(LAYER_TIME, between(point(1125U, 0), std::nullopt));
  CHECK(stepsToEnd(harness) == 0U);
  CHECK(shown(harness).empty());
}

TEST_CASE("Time filter: a new load starts with none") {
  TimedLog log(false);
  SessionHarness& harness = log.harness();
  harness.runToEnd();
  harness.setLayer(LAYER_TIME, between(point(1125U, 0), std::nullopt));
  harness.runToEnd();
  harness.open({"log"});
  harness.runToEnd();
  CHECK(shown(harness).size() == LINES);
}

TEST_CASE("ListDays: each day once, in the order of the log") {
  TimedLog log(GENERATE(false, true));
  SessionHarness& harness = log.harness();
  harness.postUnchecked(ListDays{1U});
  harness.runToEnd();
  harness.postUnchecked(ListDays{2U});
  CHECK(harness.executor().waitingCount() == 0U);  // it reads nothing

  std::vector<DaysListed> answers;
  for (const Event& event : harness.events()) {
    if (const auto* const listed = std::get_if<DaysListed>(&event)) {
      answers.push_back(*listed);
    }
  }
  REQUIRE(answers.size() == 2U);
  CHECK(answers[0].ticket == 1U);
  CHECK(answers[0].days.empty());  // nothing is loaded yet
  CHECK(answers[1].ticket == 2U);
  CHECK(answers[1].run == 1U);
  CHECK(answers[1].days == std::vector<std::string>{"11-20", "11-21"});
}

}  // namespace iv::logcat
