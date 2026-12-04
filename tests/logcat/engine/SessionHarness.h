#pragma once

// What the Session tests share.

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <functional>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "ManualExecutor.h"
#include "MemoryFileSystem.h"
#include "iv/logcat/engine/InputManager.h"
#include "iv/logcat/engine/RowText.h"
#include "iv/logcat/engine/Session.h"

namespace iv::logcat {

// Small enough that the test files take many blocks.
constexpr SessionSettings SETTINGS{256U, 3U};

struct LogFile {
  std::string content;
  uint64_t lineCount = 0U;
  uint64_t rowCount = 0U;          // lines that parse
  std::vector<uint64_t> rowLines;  // their line numbers
};

// Every seventh line does not parse. The others say who and where they are.
inline LogFile makeLog(const std::string& i_name, const uint32_t i_lineCount) {
  LogFile log;
  for (uint32_t line = 0U; line < i_lineCount; ++line) {
    if (line % 7U == 0U) {
      log.content += "--------- beginning of main\n";
    } else {
      log.content +=
          std::format("11-29 09:21:04.103  1  2 D Tag: {} {}\n", i_name, line);
      ++log.rowCount;
      log.rowLines.push_back(line);
    }
  }
  log.lineCount = i_lineCount;
  return log;
}

// Which of the waiting tasks to run next.
using Pick = std::function<size_t(size_t)>;

inline size_t oldest(const size_t /*i_count*/) { return 0U; }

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

  void fetch(const FetchRows& i_request) {
    const auto posted = m_input.post(i_request);
    REQUIRE(posted.has_value());
    handleMessages();
  }

  void copy(const FetchCopy& i_request) {
    const auto posted = m_input.post(i_request);
    REQUIRE(posted.has_value());
    allowSearchTasks();  // one more row read
    handleMessages();
  }

  void setFilters(const FilterSet& i_filters) {
    const auto posted = m_input.post(SetFilters{i_filters});
    REQUIRE(posted.has_value());
    handleMessages();
  }

  void search(const std::string& i_pattern, const bool i_ignoreCase = false) {
    const auto posted =
        m_input.post(StartSearch{TextMatch{i_pattern, i_ignoreCase}});
    REQUIRE(posted.has_value());
    allowSearchTasks();
    handleMessages();
  }

  void clearSearch() {
    REQUIRE(m_input.post(ClearSearch{}).has_value());
    handleMessages();
  }

  void fetchResults(const FetchResults& i_request) {
    const auto posted = m_input.post(i_request);
    REQUIRE(posted.has_value());
    allowSearchTasks();  // one row read
    handleMessages();
  }

  // Sends a request past InputManager's checks.
  void postUnchecked(Request i_request) {
    allowSearchTasks();
    m_looper->post(std::move(i_request));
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
      // Each waiting load or search task holds a buffer, and one row task may
      // wait for each view.
      REQUIRE(m_executor.waitingCount() <= m_taskLimit);
    }
  }

  // Every event so far.
  const std::vector<Event>& events() const { return m_events; }

 private:
  void allowSearchTasks() { m_taskLimit += SETTINGS.bufferCount + 1U; }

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
  size_t m_taskLimit = SETTINGS.bufferCount + 1U;  // tasks that may wait
};

// The load an event belongs to, or 0 for one that belongs to none.
inline uint64_t runOf(const Event& i_event) {
  return std::visit(
      [](const auto& i_value) -> uint64_t {
        if constexpr (requires { i_value.run; }) {
          return i_value.run;
        } else {
          return 0U;
        }
      },
      i_event);
}

// What one run reported.
struct Outcome {
  std::vector<uint64_t> rowCounts;
  std::vector<LoadProgress> progress;
  std::vector<EngineError> errors;
  uint32_t finishedCount = 0U;
};

inline Outcome outcomeOf(const std::vector<Event>& i_events,
                         const uint64_t i_run) {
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

inline uint64_t lastRowCount(const Outcome& i_outcome) {
  REQUIRE_FALSE(i_outcome.rowCounts.empty());
  return i_outcome.rowCounts.back();
}

// Blocks must be added in order: rows only grow, and progress only advances.
inline void checkOrdered(const Outcome& i_outcome) {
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
  ThreeFiles() : m_first(makeLog("first", 100U)), m_last(makeLog("last", 50U)) {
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

// A file system whose files throw when read past 1000 bytes.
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

// A row as a plain reading of the files would give it.
struct ExpectedRow {
  uint32_t segment = 0U;
  uint64_t line = 0U;
  uint64_t lineNumber = 0U;
  std::string message;
};

inline void append(std::vector<ExpectedRow>& o_rows, const uint32_t i_segment,
                   const std::string& i_name, const LogFile& i_log,
                   const uint64_t i_linesBefore) {
  for (const uint64_t line : i_log.rowLines) {
    o_rows.push_back(ExpectedRow{i_segment, line, i_linesBefore + line,
                                 i_name + " " + std::to_string(line)});
  }
}

// The rows of ThreeFiles.
inline std::vector<ExpectedRow> rowsOf(const ThreeFiles& i_data) {
  std::vector<ExpectedRow> rows;
  append(rows, 0U, "first", i_data.first(), 0U);
  append(rows, 2U, "last", i_data.last(), i_data.first().lineCount);
  return rows;
}

inline std::vector<RowsReady> answersOf(const std::vector<Event>& i_events) {
  std::vector<RowsReady> answers;
  for (const Event& event : i_events) {
    if (const auto* const ready = std::get_if<RowsReady>(&event)) {
      answers.push_back(*ready);
    }
  }
  return answers;
}

// Rows only get appended, so a row number means the same line at any time.
inline void checkContent(const RowsReady& i_ready,
                         const std::vector<ExpectedRow>& i_expected) {
  REQUIRE(i_ready.firstRow + i_ready.rows.size() <= i_ready.rowCount);
  REQUIRE(i_ready.rowCount <= i_expected.size());
  for (size_t index = 0U; index < i_ready.rows.size(); ++index) {
    const Row& row = i_ready.rows[index];
    const ExpectedRow& expected =
        i_expected[static_cast<size_t>(i_ready.firstRow) + index];
    CAPTURE(i_ready.firstRow, index);
    CHECK(row.id.segment == expected.segment);
    CHECK(row.id.line == expected.line);
    CHECK(row.lineNumber == expected.lineNumber);
    CHECK(RowText::of(row, row.message) == expected.message);
    CHECK(RowText::of(row, row.tag) == "Tag");
    CHECK(RowText::of(row, row.time) == "11-29 09:21:04.103");
    CHECK(row.level == LOG_LEVEL_DEBUG);
  }
}

}  // namespace iv::logcat
