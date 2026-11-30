#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <variant>
#include <vector>

#include "SessionHarness.h"

namespace iv::logcat {
namespace {

TEST_CASE("Session loads several files") {
  ThreeFiles data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);

  harness.open(ThreeFiles::paths());
  harness.runToEnd();

  const Outcome outcome = outcomeOf(harness.events(), 1U);
  CHECK(outcome.rowCounts.front() == 0U);
  data.checkLoaded(outcome);
}

TEST_CASE("Session loads the same, whatever order the tasks finish in") {
  const uint32_t seed = GENERATE(range(0U, 200U));
  CAPTURE(seed);
  std::mt19937 random(seed);
  ThreeFiles data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);

  harness.open(ThreeFiles::paths());
  harness.runToEnd([&random](const size_t i_count) {
    return static_cast<size_t>(random()) % i_count;
  });

  data.checkLoaded(outcomeOf(harness.events(), 1U));
}

TEST_CASE("Session reports a missing file and loads the others") {
  ThreeFiles data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);

  harness.open({"first", "gone", "last", "gone"});
  harness.runToEnd();

  const Outcome outcome = outcomeOf(harness.events(), 1U);
  REQUIRE(outcome.errors.size() == 2U);
  CHECK(outcome.errors[0].fileIndex == std::optional<uint32_t>(1U));
  CHECK(outcome.errors[0].error.code == base::ERROR_CODE_NOT_FOUND);
  CHECK(outcome.errors[1].fileIndex == std::optional<uint32_t>(3U));
  CHECK(outcome.finishedCount == 1U);
  CHECK(lastRowCount(outcome) == data.rowCount());
}

TEST_CASE("Session keeps what it read of a file that then fails") {
  ThreeFiles data;
  data.files().failFrom("first", 1000U);
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);

  harness.open({"first", "last"});
  harness.runToEnd();

  const Outcome outcome = outcomeOf(harness.events(), 1U);
  REQUIRE(outcome.errors.size() == 1U);
  CHECK(outcome.errors[0].fileIndex == std::optional<uint32_t>(0U));
  CHECK(outcome.errors[0].error.code == base::ERROR_CODE_IO);
  CHECK(outcome.finishedCount == 1U);
  CHECK(lastRowCount(outcome) > data.last().rowCount);
  CHECK(lastRowCount(outcome) < data.rowCount());
  checkOrdered(outcome);
}

TEST_CASE("Session finishes a load that has nothing in it") {
  MemoryFileSystem files;
  files.add("empty", "");
  ManualExecutor executor;
  SessionHarness harness(files, executor);

  harness.open({"empty", "gone", "empty"});
  harness.runToEnd();

  const Outcome outcome = outcomeOf(harness.events(), 1U);
  CHECK(outcome.errors.size() == 1U);
  CHECK(outcome.finishedCount == 1U);
  CHECK(lastRowCount(outcome) == 0U);
}

TEST_CASE("Session drops the old load when a new one is opened") {
  // Opens after every possible number of tasks of the first load.
  const uint32_t stepCount = GENERATE(range(0U, 70U));
  CAPTURE(stepCount);
  ThreeFiles data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);
  harness.open(ThreeFiles::paths());
  for (uint32_t step = 0U; step < stepCount; ++step) {
    harness.step(oldest);
  }

  harness.open({"last"});
  while (harness.step([](const size_t i_count) { return i_count - 1U; })) {
  }

  const auto isNewer = [](const Event& i_event) {
    return runOf(i_event) == 2U;
  };
  const auto firstNewer = std::ranges::find_if(harness.events(), isNewer);
  CHECK(std::all_of(firstNewer, harness.events().end(), isNewer));
  const Outcome outcome = outcomeOf(harness.events(), 2U);
  CHECK(outcome.errors.empty());
  CHECK(outcome.finishedCount == 1U);
  CHECK(lastRowCount(outcome) == data.last().rowCount);
}

TEST_CASE("Session stops loading when closed") {
  const uint32_t stepCount = GENERATE(range(0U, 10U));
  CAPTURE(stepCount);
  ThreeFiles data;
  ManualExecutor executor;
  SessionHarness harness(data.files(), executor);
  harness.open(ThreeFiles::paths());
  for (uint32_t step = 0U; step < stepCount; ++step) {
    harness.step(oldest);
  }

  harness.close();
  const size_t eventCount = harness.events().size();
  harness.runToEnd();

  CHECK(harness.events().size() == eventCount);  // nothing after the close
  const Outcome closed = outcomeOf(harness.events(), 2U);
  CHECK(closed.rowCounts == std::vector<uint64_t>{0U});
  CHECK(outcomeOf(harness.events(), 1U).finishedCount == 0U);
}

TEST_CASE("Session ends the whole load when a task throws") {
  const LogFile log = makeLog("log", 100U);
  ThrowingFileSystem files(log.content);
  ManualExecutor executor;
  SessionHarness harness(files, executor);

  harness.open({"a", "b"});
  harness.runToEnd();

  const Outcome outcome = outcomeOf(harness.events(), 1U);
  REQUIRE(outcome.errors.size() == 1U);
  CHECK_FALSE(outcome.errors[0].fileIndex.has_value());
  CHECK(outcome.errors[0].error.message == "injected exception");
  CHECK(outcome.finishedCount == 0U);
  CHECK(lastRowCount(outcome) > 0U);  // what was read before stays
  CHECK(lastRowCount(outcome) < log.rowCount);
}

TEST_CASE("Session can be destroyed while its tasks are still to run") {
  const uint32_t stepCount = GENERATE(range(0U, 10U));
  CAPTURE(stepCount);
  ThreeFiles data;
  ManualExecutor executor;
  std::optional<SessionHarness> harness;
  harness.emplace(data.files(), executor);
  harness->open(ThreeFiles::paths());
  for (uint32_t step = 0U; step < stepCount; ++step) {
    harness->step(oldest);
  }
  REQUIRE(executor.waitingCount() > 0U);

  harness.reset();

  // The tasks post to the looper they keep alive. AddressSanitizer would
  // report any use of the session.
  while (executor.waitingCount() > 0U) {
    executor.run(0U);
  }
  SUCCEED();
}

}  // namespace
}  // namespace iv::logcat
