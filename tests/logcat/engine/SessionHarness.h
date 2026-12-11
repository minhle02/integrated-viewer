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

#include "InputManager.h"
#include "ManualExecutor.h"
#include "MemoryFileSystem.h"
#include "Session.h"
#include "iv/logcat/api/RowText.h"
#include "iv/ports/FileRefs.h"

namespace iv::logcat {

// Small enough that the test files take many blocks.
constexpr EngineSettings SETTINGS{256U, 3U};

struct LogFile {
  std::string content;
  uint64_t lineCount = 0U;
  uint64_t rowCount = 0U;          // every line is a row
  std::vector<uint64_t> rowLines;  // their line numbers
};

// The line that is not logcat, every seventh of makeLog's.
inline constexpr std::string_view MARKER_LINE = "--------- beginning of main";

// Whether a line of makeLog is the marker rather than a logcat line.
inline bool isMarker(const uint64_t i_line) { return i_line % 7U == 0U; }

// Every seventh line is not logcat, but a row all the same. The others say who
// and where they are.
inline LogFile makeLog(const std::string& i_name, const uint32_t i_lineCount) {
  LogFile log;
  for (uint32_t line = 0U; line < i_lineCount; ++line) {
    if (isMarker(line)) {
      log.content += std::format("{}\n", MARKER_LINE);
    } else {
      log.content +=
          std::format("11-29 09:21:04.103  1  2 D Tag: {} {}\n", i_name, line);
    }
    ++log.rowCount;
    log.rowLines.push_back(line);
  }
  log.lineCount = i_lineCount;
  return log;
}

// The layer of a search, as the app makes it: one filter on the whole line.
inline std::vector<Filter> searchFor(const std::string& i_pattern,
                                     const bool i_ignoreCase = false) {
  Predicate when;
  when.line = TextMatch{i_pattern, i_ignoreCase};
  return {Filter{0U, FILTER_KIND_POSITIVE, true, when}};
}

// A layer of one negative filter on the message.
inline std::vector<Filter> hidingMessage(const std::string& i_pattern) {
  Predicate when;
  when.message = TextMatch{i_pattern, false};
  return {Filter{1U, FILTER_KIND_NEGATIVE, true, when}};
}

// Which of the waiting tasks to run next.
using Pick = std::function<size_t(size_t)>;

inline size_t oldest(const size_t /*i_count*/) { return 0U; }

// A session with no threads: the test decides what happens next.
class SessionHarness {
 public:
  // i_files and i_executor must outlive the harness and the executor's tasks.
  // With i_caches, files are read through their caches, as i_settings say.
  SessionHarness(ports::FileSystem& i_files, ManualExecutor& i_executor,
                 ports::CacheStore* const i_caches = nullptr,
                 const EngineSettings& i_settings = SETTINGS)
      : m_executor(i_executor),
        m_looper(std::make_shared<Looper>()),
        m_session(Ports{i_files, i_executor, nullptr, nullptr, i_caches},
                  m_looper, i_settings, [] {}),
        m_input(*m_looper) {}

  // Handles what other threads posted meanwhile.
  void handlePosted() { handleMessages(); }

  void open(std::vector<std::filesystem::path> i_paths) {
    const auto posted = m_input.post(
        OpenFiles{ports::FileRefs::of(ports::VOLUME_ID_FILES, i_paths)});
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
    allowMoreTasks();  // one more row read
    handleMessages();
  }

  // Sets a layer, which also makes the blocks of the load stale for it.
  void setLayer(const Layer i_layer, std::vector<Filter> i_filters,
                const LayerExtent i_extent = LAYER_EXTENT_ALL) {
    const auto posted =
        m_input.post(SetLayer{i_layer, std::move(i_filters), i_extent});
    REQUIRE(posted.has_value());
    allowMoreTasks();
    handleMessages();
  }

  // The filters of the list, which is layer 1.
  void setFilters(std::vector<Filter> i_filters) {
    setLayer(LAYER_FILTERS, std::move(i_filters));
  }

  // A search of the lines the log has now, as the app makes it.
  void search(const std::string& i_pattern, const bool i_ignoreCase = false) {
    setLayer(LAYER_SEARCH, searchFor(i_pattern, i_ignoreCase),
             LAYER_EXTENT_SHOWN);
  }

  void clearSearch() { setLayer(LAYER_SEARCH, {}); }

  // The rows of the search results.
  void fetchResults(FetchRows i_request) {
    i_request.panel = PANEL_SEARCH;
    const auto posted = m_input.post(i_request);
    REQUIRE(posted.has_value());
    allowMoreTasks();  // one row read
    handleMessages();
  }

  // Sends a request past InputManager's checks.
  void postUnchecked(Request i_request) {
    allowMoreTasks();
    m_looper->post(std::move(i_request));
    handleMessages();
  }

  void close() {
    REQUIRE(m_input.post(CloseSession{}).has_value());
    handleMessages();
  }

  ManualExecutor& executor() { return m_executor; }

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
      // Each waiting load or recheck task holds a buffer, and one row task may
      // wait for each panel.
      REQUIRE(m_executor.waitingCount() <= m_taskLimit);
    }
  }

  // Every event so far.
  const std::vector<Event>& events() const { return m_events; }

 private:
  void allowMoreTasks() { m_taskLimit += SETTINGS.bufferCount + 2U; }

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
  size_t m_taskLimit = SETTINGS.bufferCount + 2U;  // tasks that may wait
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

// Which view of a panel, in which run: both numbers together name it.
struct Which {
  uint64_t run = 0U;
  Panel panel = PANEL_LOG;
  uint64_t view = 0U;
};

// What one run reported. The row counts are those of one view of a panel.
struct Outcome {
  std::vector<uint64_t> rowCounts;
  std::vector<LoadProgress> progress;
  std::vector<EngineError> errors;
  uint32_t finishedCount = 0U;
};

inline Outcome outcomeOf(const std::vector<Event>& i_events,
                         const Which& i_which) {
  Outcome outcome;
  for (const Event& event : i_events) {
    if (runOf(event) != i_which.run) {
      continue;
    }
    if (const auto* const rows = std::get_if<PanelProgress>(&event)) {
      if (rows->panel == i_which.panel && rows->view == i_which.view) {
        outcome.rowCounts.push_back(rows->rowCount);
      }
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

// What a run reported, with the first view of its log.
inline Outcome outcomeOf(const std::vector<Event>& i_events,
                         const uint64_t i_run) {
  return outcomeOf(i_events, Which{i_run, PANEL_LOG, 0U});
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

// Three files of one block each, of the tags Net, Audio and Net.
class ThreeBlocks {
 public:
  ThreeBlocks() {
    m_files.add("a", blockOf("Net", "a"));
    m_files.add("b", blockOf("Audio", "b"));
    m_files.add("c", blockOf("Net", "c"));
  }

  MemoryFileSystem& files() { return m_files; }
  static std::vector<std::filesystem::path> paths() { return {"a", "b", "c"}; }

 private:
  static std::string blockOf(const std::string& i_tag,
                             const std::string& i_name) {
    std::string text;
    for (uint32_t line = 0U; line < 3U; ++line) {
      text += std::format("11-29 09:21:04.103  1  2 D {}: {} {}\n", i_tag,
                          i_name, line);
    }
    return text;
  }

  MemoryFileSystem m_files;
};

// A file system whose files throw when read past 1000 bytes.
class ThrowingFileSystem final : public ports::FileSystem {
 public:
  explicit ThrowingFileSystem(std::string i_content)
      : m_content(std::move(i_content)) {}

  std::expected<std::unique_ptr<ports::ByteSource>, base::Error> open(
      const ports::FileRef& /*i_file*/) override {
    return std::make_unique<Source>(m_content);
  }

  std::expected<std::string, base::Error> identity(
      const ports::FileRef& /*i_file*/) override {
    return "throwing";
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
  bool logcat = true;  // false: the marker, with only a message
};

inline void append(std::vector<ExpectedRow>& o_rows, const uint32_t i_segment,
                   const std::string& i_name, const LogFile& i_log,
                   const uint64_t i_linesBefore) {
  for (const uint64_t line : i_log.rowLines) {
    const bool marker = isMarker(line);
    o_rows.push_back(ExpectedRow{
        i_segment, line, i_linesBefore + line,
        marker ? std::string(MARKER_LINE) : i_name + " " + std::to_string(line),
        !marker});
  }
}

// The rows of ThreeFiles.
inline std::vector<ExpectedRow> rowsOf(const ThreeFiles& i_data) {
  std::vector<ExpectedRow> rows;
  append(rows, 0U, "first", i_data.first(), 0U);
  append(rows, 2U, "last", i_data.last(), i_data.first().lineCount);
  return rows;
}

// The answers to fetches of the rows of a panel.
inline std::vector<RowsReady> answersOf(const std::vector<Event>& i_events,
                                        const Panel i_panel = PANEL_LOG) {
  std::vector<RowsReady> answers;
  for (const Event& event : i_events) {
    const auto* const ready = std::get_if<RowsReady>(&event);
    if (ready != nullptr && ready->panel == i_panel) {
      answers.push_back(*ready);
    }
  }
  return answers;
}

// What one view of a panel reported.
struct Found {
  std::vector<PanelProgress> progress;
  std::vector<PanelError> errors;
  std::vector<RowsReady> answers;
  uint32_t finishedCount = 0U;
};

inline Found foundBy(const std::vector<Event>& i_events, const Which i_which) {
  Found found;
  for (const Event& event : i_events) {
    const auto isThis = [i_which](const auto& i_value) {
      return i_value.run == i_which.run && i_value.panel == i_which.panel &&
             i_value.view == i_which.view;
    };
    if (const auto* const progress = std::get_if<PanelProgress>(&event)) {
      if (isThis(*progress)) {
        found.progress.push_back(*progress);
      }
    } else if (const auto* const error = std::get_if<PanelError>(&event)) {
      if (isThis(*error)) {
        found.errors.push_back(*error);
      }
    } else if (const auto* const ready = std::get_if<RowsReady>(&event)) {
      if (isThis(*ready)) {
        found.answers.push_back(*ready);
      }
    } else if (const auto* const done = std::get_if<PanelFinished>(&event)) {
      found.finishedCount += isThis(*done) ? 1U : 0U;
    }
  }
  return found;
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
    if (expected.logcat) {
      CHECK(RowText::of(row, row.tag) == "Tag");
      CHECK(RowText::time(row) == "11-29 09:21:04.103");
      CHECK(row.level == LOG_LEVEL_DEBUG);
    } else {
      CHECK(RowText::of(row, row.tag).empty());
      CHECK(RowText::time(row).empty());
      CHECK(row.level == LOG_LEVEL_UNKNOWN);
    }
  }
}

}  // namespace iv::logcat
