// The engine as an app runs it: its own thread, a thread pool and real files.
// Mostly useful under the sanitizers. Only the test's thread checks anything.

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <memory>
#include <semaphore>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "iv/logcat/engine/InputManager.h"
#include "iv/logcat/engine/LooperThread.h"
#include "iv/logcat/engine/RowText.h"
#include "iv/logcat/engine/Session.h"
#include "iv/platform/StdFileSystem.h"
#include "iv/platform/ThreadPool.h"

namespace iv::logcat {
namespace {

// Small enough that every file takes many blocks.
constexpr SessionSettings SETTINGS{4096U, 5U};
constexpr uint32_t FILE_COUNT = 4U;
constexpr uint32_t LINES_PER_FILE = 8000U;

// Log files on disk, removed when the test ends.
class LogFiles {
 public:
  LogFiles()
      : m_folder(
            std::filesystem::temp_directory_path() /
            std::format(
                "iv-threads-{}",
                std::chrono::steady_clock::now().time_since_epoch().count())) {
    std::filesystem::create_directories(m_folder);
    for (uint32_t file = 0U; file < FILE_COUNT; ++file) {
      m_paths.push_back(m_folder / std::format("{}.log", file));
      std::ofstream out(m_paths.back(), std::ios::binary);
      for (uint32_t line = 0U; line < LINES_PER_FILE; ++line) {
        if (line % 11U == 0U) {
          out << "--------- beginning of main\n";
          continue;
        }
        const std::string message = std::format("file {} line {}", file, line);
        out << std::format("11-29 09:21:04.103  1  2 D Tag: {}\n", message);
        m_messages.push_back(message);
      }
    }
  }
  LogFiles(const LogFiles&) = delete;
  LogFiles& operator=(const LogFiles&) = delete;
  ~LogFiles() {
    std::error_code ignored;
    std::filesystem::remove_all(m_folder, ignored);
  }

  const std::vector<std::filesystem::path>& paths() const { return m_paths; }

  std::vector<std::string> messagesNotEndingIn(const char i_last) const {
    std::vector<std::string> messages = m_messages;
    std::erase_if(messages, [i_last](const std::string& i_message) {
      return i_message.back() == i_last;
    });
    return messages;
  }
  uint64_t rowCount() const { return m_messages.size(); }

  // The number of rows that are not what the files hold at their place.
  size_t wrongRows(const RowsReady& i_ready) const {
    size_t wrong = 0U;
    for (size_t index = 0U; index < i_ready.rows.size(); ++index) {
      const size_t row = static_cast<size_t>(i_ready.firstRow) + index;
      if (row >= m_messages.size() ||
          RowText::of(i_ready.rows[index], i_ready.rows[index].message) !=
              m_messages[row]) {
        ++wrong;
      }
    }
    return wrong;
  }

 private:
  std::filesystem::path m_folder;
  std::vector<std::filesystem::path> m_paths;
  std::vector<std::string> m_messages;  // one per row
};

// One engine, wired as an app wires it.
class Panel {
 public:
  Panel(ports::FileSystem& i_files, ports::Executor& i_executor)
      : m_looper(std::make_shared<Looper>()),
        m_session(Ports{i_files, i_executor}, m_looper, SETTINGS,
                  [this] { m_wake.release(); }),
        m_input(*m_looper),
        m_thread(*m_looper, m_session) {
    m_thread.start();
  }
  Panel(const Panel&) = delete;
  Panel& operator=(const Panel&) = delete;
  ~Panel() { m_thread.shutdown(); }

  void post(Request i_request) {
    const auto posted = m_input.post(std::move(i_request));
    REQUIRE(posted.has_value());
  }

  // Collects events until i_done accepts one of them. False after 30 seconds,
  // so that a lost message fails the test instead of hanging it.
  template <class Predicate>
  bool waitFor(const Predicate& i_done) {
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (std::chrono::steady_clock::now() < deadline) {
      if (!m_wake.try_acquire_for(std::chrono::milliseconds(100))) {
        continue;
      }
      bool done = false;
      for (Event& event : m_session.drain()) {
        done = done || i_done(event);
        m_events.push_back(std::move(event));
      }
      if (done) {
        return true;
      }
    }
    return false;
  }

  bool waitForEndOf(const uint64_t i_run) {
    return waitFor([i_run](const Event& i_event) {
      const auto* const finished = std::get_if<LoadFinished>(&i_event);
      return finished != nullptr && finished->run == i_run;
    });
  }

  // Whether any load has finished, without waiting.
  bool hasFinished() {
    for (Event& event : m_session.drain()) {
      m_events.push_back(std::move(event));
    }
    return std::ranges::any_of(m_events, [](const Event& i_event) {
      return std::holds_alternative<LoadFinished>(i_event);
    });
  }

  const std::vector<Event>& events() const { return m_events; }

 private:
  std::counting_semaphore<> m_wake{0};  // used by m_session
  std::shared_ptr<Looper> m_looper;
  Session m_session;
  InputManager m_input;
  LooperThread m_thread;
  std::vector<Event> m_events;
};

struct Totals {
  uint64_t rowCount = 0U;  // of the run asked about
  size_t answerCount = 0U;
  size_t wrongRows = 0U;
  size_t errorCount = 0U;
};

Totals totalsOf(const std::vector<Event>& i_events, const LogFiles& i_logs,
                const uint64_t i_run) {
  Totals totals;
  for (const Event& event : i_events) {
    if (const auto* const rows = std::get_if<RowCountChanged>(&event)) {
      if (rows->run == i_run) {
        totals.rowCount = rows->rowCount;
      }
    } else if (const auto* const ready = std::get_if<RowsReady>(&event)) {
      ++totals.answerCount;
      totals.wrongRows += i_logs.wrongRows(*ready);
    } else if (std::holds_alternative<EngineError>(event)) {
      ++totals.errorCount;
    }
  }
  return totals;
}

// A fetch of a different place each time.
FetchRows fetchNumber(const uint32_t i_number) {
  return FetchRows{uint64_t{i_number * 977U % 29000U}, 40U};
}

TEST_CASE("Threads: every row of a load is served with its content") {
  const LogFiles logs;
  platform::StdFileSystem files;
  platform::ThreadPool pool(4U);
  Panel panel(files, pool);

  panel.post(OpenFiles{logs.paths()});
  REQUIRE(panel.waitForEndOf(1U));
  uint64_t served = 0U;
  while (served < logs.rowCount()) {
    panel.post(FetchRows{served, 1000U});
    REQUIRE(panel.waitFor([&served](const Event& i_event) {
      const auto* const ready = std::get_if<RowsReady>(&i_event);
      if (ready == nullptr || ready->firstRow != served) {
        return false;
      }
      served += ready->rows.size();
      return true;
    }));
  }

  const Totals totals = totalsOf(panel.events(), logs, 1U);
  CHECK(served == logs.rowCount());
  CHECK(totals.rowCount == logs.rowCount());
  CHECK(totals.wrongRows == 0U);
  CHECK(totals.errorCount == 0U);
}

TEST_CASE("Threads: rows fetched during a load are right") {
  const LogFiles logs;
  platform::StdFileSystem files;
  platform::ThreadPool pool(4U);
  Panel panel(files, pool);

  panel.post(OpenFiles{logs.paths()});
  uint32_t number = 0U;
  REQUIRE(panel.waitFor([&](const Event& i_event) {
    panel.post(fetchNumber(number++));
    return std::holds_alternative<LoadFinished>(i_event);
  }));

  const Totals totals = totalsOf(panel.events(), logs, 1U);
  CHECK(totals.rowCount == logs.rowCount());
  CHECK(totals.wrongRows == 0U);
  CHECK(totals.errorCount == 0U);
  CHECK(std::ranges::any_of(panel.events(), [&logs](const Event& i_event) {
    const auto* const ready = std::get_if<RowsReady>(&i_event);
    return ready != nullptr && !ready->rows.empty() &&
           ready->rowCount < logs.rowCount();
  }));
}

// Drops the rows whose line number ends in 7, and marks those ending in 1. With
// a second condition, a filter writes what it finds, so ThreadSanitizer would
// notice two threads using the same copy.
FilterSet withoutSevens() {
  Predicate sevens;
  sevens.levels = 1U << LOG_LEVEL_DEBUG;  // every line of the test
  sevens.message = TextMatch{"7$", false};
  Predicate ones = sevens;
  ones.message = TextMatch{"1$", false};
  return FilterSet{{Filter{1U, FILTER_KIND_NEGATIVE, true, sevens},
                    Filter{2U, FILTER_KIND_COLOR, true, ones}},
                   {}};
}

TEST_CASE("Threads: filters changed during loads leave the newest right") {
  const LogFiles logs;
  platform::StdFileSystem files;
  platform::ThreadPool pool(4U);
  Panel panel(files, pool);
  panel.post(OpenFiles{logs.paths()});

  // Each change starts a load whose tasks use filters of their own.
  uint64_t run = 1U;
  for (uint32_t round = 0U; round < 30U; ++round) {
    panel.post(SetFilters{round % 2U == 0U ? FilterSet{} : withoutSevens()});
    ++run;
    panel.post(fetchNumber(round));
    std::this_thread::sleep_for(std::chrono::microseconds(round * 150U));
  }
  panel.post(SetFilters{withoutSevens()});
  ++run;
  REQUIRE(panel.waitForEndOf(run));
  std::vector<std::string> rows;
  size_t wronglyMarked = 0U;
  uint64_t served = 0U;
  const uint64_t rowCount = totalsOf(panel.events(), logs, run).rowCount;
  while (served < rowCount) {
    panel.post(FetchRows{served, 1000U});
    REQUIRE(panel.waitFor([&](const Event& i_event) {
      const auto* const ready = std::get_if<RowsReady>(&i_event);
      if (ready == nullptr || ready->run != run || ready->firstRow != served) {
        return false;
      }
      for (const Row& row : ready->rows) {
        const std::string_view message = RowText::of(row, row.message);
        rows.emplace_back(message);
        const std::vector<FilterId> marks = message.ends_with('1')
                                                ? std::vector<FilterId>{2U}
                                                : std::vector<FilterId>{};
        wronglyMarked += row.matchingFilters == marks ? 0U : 1U;
      }
      served += ready->rows.size();
      return true;
    }));
  }

  CHECK(rows == logs.messagesNotEndingIn('7'));
  CHECK(wronglyMarked == 0U);
}

TEST_CASE("Threads: loads replaced at any moment leave the newest right") {
  const LogFiles logs;
  platform::StdFileSystem files;
  platform::ThreadPool pool(4U);
  Panel panel(files, pool);

  uint64_t run = 0U;
  for (uint32_t round = 0U; round < 30U; ++round) {
    panel.post(OpenFiles{logs.paths()});
    ++run;
    panel.post(fetchNumber(round));
    std::this_thread::sleep_for(std::chrono::microseconds(round * 150U));
    if (round % 4U == 0U) {
      panel.post(CloseSession{});
      ++run;
    }
  }
  panel.post(OpenFiles{logs.paths()});
  ++run;
  REQUIRE(panel.waitForEndOf(run));
  panel.post(FetchRows{uint64_t{0}, 100U});
  REQUIRE(panel.waitFor([run](const Event& i_event) {
    const auto* const ready = std::get_if<RowsReady>(&i_event);
    return ready != nullptr && ready->run == run && ready->rows.size() == 100U;
  }));

  const Totals totals = totalsOf(panel.events(), logs, run);
  CHECK(totals.rowCount == logs.rowCount());
  CHECK(totals.wrongRows == 0U);
  CHECK(totals.errorCount == 0U);
}

TEST_CASE("Threads: closing an engine mid-load leaves the others working") {
  const LogFiles logs;
  platform::StdFileSystem files;
  platform::ThreadPool pool(4U);
  Panel keeper(files, pool);
  keeper.post(OpenFiles{logs.paths()});

  // Most close while their tasks are queued or running on the shared pool.
  uint32_t closedMidLoad = 0U;
  for (uint32_t round = 0U; round < 30U; ++round) {
    Panel closing(files, pool);
    closing.post(OpenFiles{logs.paths()});
    closing.post(fetchNumber(round));
    std::this_thread::sleep_for(std::chrono::microseconds(round * 100U));
    closedMidLoad += closing.hasFinished() ? 0U : 1U;
  }
  CHECK(closedMidLoad > 0U);
  REQUIRE(keeper.waitForEndOf(1U));

  const Totals totals = totalsOf(keeper.events(), logs, 1U);
  CHECK(totals.rowCount == logs.rowCount());
  CHECK(totals.errorCount == 0U);
}

TEST_CASE("Threads: an app can shut down in the middle of a load") {
  const LogFiles logs;
  platform::StdFileSystem files;
  uint32_t stoppedMidLoad = 0U;
  for (uint32_t round = 0U; round < 20U; ++round) {
    platform::ThreadPool pool(4U);
    auto panel = std::make_unique<Panel>(files, pool);
    panel->post(OpenFiles{logs.paths()});
    panel->post(fetchNumber(round));
    std::this_thread::sleep_for(std::chrono::microseconds(round * 200U));

    stoppedMidLoad += panel->hasFinished() ? 0U : 1U;

    // Half of the rounds stop the pool while the engine is still there.
    if (round % 2U == 0U) {
      pool.shutdown();
    }
    panel.reset();
  }
  // The sanitizers report any use of what is gone.
  CHECK(stoppedMidLoad > 0U);
}

}  // namespace
}  // namespace iv::logcat
