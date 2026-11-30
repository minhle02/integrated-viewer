#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "ManualExecutor.h"
#include "MemoryFileSystem.h"
#include "iv/logcat/engine/InputManager.h"
#include "iv/logcat/engine/Session.h"

namespace iv::logcat {
namespace {

// Small enough that the test files take many blocks.
constexpr SessionSettings SETTINGS{256U, 3U};

struct LogFile {
  std::string content;
  uint64_t lineCount = 0U;
  uint64_t rowCount = 0U;  // lines that parse
};

LogFile makeLog(const uint32_t i_lineCount) {
  LogFile log;
  for (uint32_t line = 0U; line < i_lineCount; ++line) {
    if (line % 7U == 0U) {
      log.content += "--------- beginning of main\n";
    } else {
      log.content += std::format(
          "11-29 09:21:04.103  1  2 D Tag: message number {}\n", line);
      ++log.rowCount;
    }
  }
  log.lineCount = i_lineCount;
  return log;
}

// Which of the waiting tasks to run next.
using Pick = std::function<size_t(size_t)>;

size_t oldest(const size_t /*i_count*/) { return 0U; }

// A session with no threads: the test decides what happens next.
class SessionHarness {
 public:
  // i_files and i_executor must outlive the harness and the executor's tasks.
  SessionHarness(ports::FileSystem& i_files, ManualExecutor& i_executor)
      : m_executor(i_executor),
        m_looper(std::make_shared<Looper>()),
        m_session(Ports{i_files, i_executor}, m_looper, SETTINGS, [] {}),
        m_input(*m_looper) {}

  void open(std::vector<std::filesystem::path> i_paths) {
    const auto posted = m_input.post(OpenFiles{std::move(i_paths)});
    REQUIRE(posted.has_value());
    handleMessages();
  }

  void close() {
    REQUIRE(m_input.post(CloseSession{}).has_value());
    handleMessages();
  }

  // Runs one task and handles its result. Returns false if none was waiting.
  bool step(const Pick& i_pick) {
    if (m_executor.waitingCount() == 0U) {
      return false;
    }
    m_executor.run(i_pick(m_executor.waitingCount()));
    handleMessages();
    return true;
  }

  void runToEnd(const Pick& i_pick = oldest) {
    while (step(i_pick)) {
      // Each waiting task holds a buffer, so there are never more.
      REQUIRE(m_executor.waitingCount() <= SETTINGS.bufferCount);
    }
  }

  // Every event so far.
  const std::vector<Event>& events() const { return m_events; }

 private:
  // Collecting after each message keeps the outbox from replacing progress.
  void handleMessages() {
    while (m_looper->loopOnce(m_session)) {
      for (Event& event : m_session.drain()) {
        m_events.push_back(std::move(event));
      }
    }
  }

  ManualExecutor& m_executor;
  std::shared_ptr<Looper> m_looper;
  Session m_session;
  InputManager m_input;
  std::vector<Event> m_events;
};

uint64_t runOf(const Event& i_event) {
  return std::visit([](const auto& i_value) { return i_value.run; }, i_event);
}

// What one run reported.
struct Outcome {
  std::vector<uint64_t> rowCounts;
  std::vector<LoadProgress> progress;
  std::vector<EngineError> errors;
  uint32_t finishedCount = 0U;
};

Outcome outcomeOf(const std::vector<Event>& i_events, const uint64_t i_run) {
  Outcome outcome;
  for (const Event& event : i_events) {
    if (runOf(event) != i_run) {
      continue;
    }
    if (const auto* const rows = std::get_if<RowCountChanged>(&event)) {
      outcome.rowCounts.push_back(rows->rowCount);
    } else if (const auto* const progress = std::get_if<LoadProgress>(&event)) {
      outcome.progress.push_back(*progress);
    } else if (const auto* const error = std::get_if<EngineError>(&event)) {
      outcome.errors.push_back(*error);
    } else if (std::holds_alternative<LoadFinished>(event)) {
      ++outcome.finishedCount;
    }
  }
  return outcome;
}

uint64_t lastRowCount(const Outcome& i_outcome) {
  REQUIRE_FALSE(i_outcome.rowCounts.empty());
  return i_outcome.rowCounts.back();
}

// Blocks must be added in order: rows only grow, and progress only advances.
void checkOrdered(const Outcome& i_outcome) {
  CHECK(std::ranges::is_sorted(i_outcome.rowCounts));
  for (size_t index = 1U; index < i_outcome.progress.size(); ++index) {
    const LoadProgress& before = i_outcome.progress[index - 1U];
    const LoadProgress& after = i_outcome.progress[index];
    CHECK(before.lineCount < after.lineCount);
    CHECK((before.fileIndex < after.fileIndex ||
           (before.fileIndex == after.fileIndex &&
            before.fileBytesDone < after.fileBytesDone)));
  }
}

// Files of 100, 0 and 50 lines.
class ThreeFiles {
 public:
  ThreeFiles() : m_first(makeLog(100U)), m_last(makeLog(50U)) {
    m_files.add("first", m_first.content);
    m_files.add("empty", "");
    m_files.add("last", m_last.content);
  }

  MemoryFileSystem& files() { return m_files; }
  static std::vector<std::filesystem::path> paths() {
    return {"first", "empty", "last"};
  }
  const LogFile& first() const { return m_first; }
  const LogFile& last() const { return m_last; }
  uint64_t rowCount() const { return m_first.rowCount + m_last.rowCount; }
  uint64_t lineCount() const { return m_first.lineCount + m_last.lineCount; }

  void checkLoaded(const Outcome& i_outcome) const {
    CHECK(i_outcome.errors.empty());
    CHECK(i_outcome.finishedCount == 1U);
    CHECK(lastRowCount(i_outcome) == rowCount());
    REQUIRE(i_outcome.progress.size() > 3U);  // many blocks
    const LoadProgress& done = i_outcome.progress.back();
    CHECK(done.lineCount == lineCount());
    CHECK(done.fileIndex == 2U);
    CHECK(done.fileCount == 3U);
    CHECK(done.fileSize == m_last.content.size());
    CHECK(done.fileBytesDone == m_last.content.size());
    checkOrdered(i_outcome);
  }

 private:
  MemoryFileSystem m_files;
  LogFile m_first;
  LogFile m_last;
};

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

// A file system whose files throw when read past some point.
class ThrowingFileSystem final : public ports::FileSystem {
 public:
  explicit ThrowingFileSystem(std::string i_content)
      : m_content(std::move(i_content)) {}

  std::expected<std::unique_ptr<ports::ByteSource>, base::Error> open(
      const std::filesystem::path& /*i_path*/) override {
    return std::make_unique<Source>(m_content);
  }

 private:
  class Source final : public ports::ByteSource {
   public:
    explicit Source(const std::string& i_content) : m_source(i_content) {}

    uint64_t size() const override { return m_source.size(); }

    std::expected<size_t, base::Error> read(
        const uint64_t i_offset, const std::span<std::byte> o_buffer) override {
      if (i_offset >= 1000U) {
        throw std::runtime_error("injected exception");
      }
      return m_source.read(i_offset, o_buffer);
    }

   private:
    MemoryByteSource m_source;
  };

  std::string m_content;
};

TEST_CASE("Session ends the whole load when a task throws") {
  const LogFile log = makeLog(100U);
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
