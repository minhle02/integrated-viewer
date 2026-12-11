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
#include <future>
#include <memory>
#include <random>
#include <semaphore>
#include <span>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "iv/bridge/LocalBridge.h"
#include "iv/logcat/api/Engine.h"
#include "iv/logcat/api/RowText.h"
#include "iv/logcat/engine/EngineSettings.h"
#include "iv/logcat/engine/Ports.h"
#include "iv/platform/StdFileSystem.h"
#include "iv/platform/ThreadPool.h"
#include "iv/ports/FileRefs.h"

namespace iv::logcat {
namespace {

// Small enough that every file takes many blocks.
constexpr EngineSettings SETTINGS{4096U, 5U};
constexpr uint32_t FILE_COUNT = 4U;
constexpr uint32_t LINES_PER_FILE = 8000U;

// Log files on disk, removed when the test ends.
class LogFiles {
 public:
  LogFiles()
      : m_folder(std::filesystem::temp_directory_path() /
                 std::format("iv-threads-{}-{}", std::random_device{}(),
                             std::random_device{}())) {
    std::filesystem::create_directories(m_folder);
    for (uint32_t file = 0U; file < FILE_COUNT; ++file) {
      m_paths.push_back(m_folder / std::format("{}.log", file));
      std::ofstream out(m_paths.back(), std::ios::binary);
      for (uint32_t line = 0U; line < LINES_PER_FILE; ++line) {
        // Not logcat, but a row too, whose message is its whole line.
        if (line % 11U == 0U) {
          out << "--------- beginning of main\n";
          m_messages.emplace_back("--------- beginning of main");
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
  // The message of each row.
  const std::vector<std::string>& messages() const { return m_messages; }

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

// Real files, but reads of one of them wait until release() is called, so that
// a load of it cannot finish before then. They give up after 30 seconds, so
// that a test which never releases them fails instead of hanging.
class HeldFileSystem final : public ports::FileSystem {
 public:
  explicit HeldFileSystem(std::filesystem::path i_held)
      : m_held(std::move(i_held)), m_gate(m_release.get_future().share()) {}

  // Call it once.
  void release() { m_release.set_value(); }

  std::expected<std::unique_ptr<ports::ByteSource>, base::Error> open(
      const ports::FileRef& i_file) override {
    auto source = m_files.open(i_file);
    if (!source || i_file.path != m_held) {
      return source;
    }
    return std::make_unique<HeldSource>(std::move(*source), m_gate);
  }

  // Not held: the identity of a file does not wait for it.
  std::expected<std::string, base::Error> identity(
      const ports::FileRef& i_file) override {
    return m_files.identity(i_file);
  }

 private:
  class HeldSource final : public ports::ByteSource {
   public:
    HeldSource(std::unique_ptr<ports::ByteSource> i_source,
               std::shared_future<void> i_gate)
        : m_source(std::move(i_source)), m_gate(std::move(i_gate)) {}

    uint64_t size() const override { return m_source->size(); }

    std::expected<size_t, base::Error> read(
        const uint64_t i_offset, const std::span<std::byte> o_buffer) override {
      if (m_gate.wait_for(std::chrono::seconds(30)) !=
          std::future_status::ready) {
        return std::unexpected(
            base::Error{base::ERROR_CODE_IO, "never released"});
      }
      return m_source->read(i_offset, o_buffer);
    }

   private:
    std::unique_ptr<ports::ByteSource> m_source;
    std::shared_future<void> m_gate;  // a copy of its own, for its thread
  };

  platform::StdFileSystem m_files;
  std::filesystem::path m_held;
  std::promise<void> m_release;
  std::shared_future<void> m_gate;
};

// One engine, wired as an app wires it.
class Wired {
 public:
  Wired(ports::FileSystem& i_files, ports::Executor& i_executor)
      : m_engine(bridge::LocalBridge::connect(Ports{i_files, i_executor},
                                              SETTINGS,
                                              [this] { m_wake.release(); })) {}
  Wired(const Wired&) = delete;
  Wired& operator=(const Wired&) = delete;
  ~Wired() { m_engine.reset(); }

  void post(Request i_request) {
    const auto posted = m_engine->post(std::move(i_request));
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
      for (Event& event : m_engine->drain()) {
        done = done || i_done(event);
        m_events.push_back(std::move(event));
      }
      if (done) {
        return true;
      }
    }
    return false;
  }

  // Like waitFor, but an event collected before also counts.
  template <class Predicate>
  bool waitForSeen(const Predicate& i_done) {
    return std::ranges::any_of(m_events, i_done) || waitFor(i_done);
  }

  bool waitForEndOf(const uint64_t i_run) {
    return waitForSeen([i_run](const Event& i_event) {
      const auto* const finished = std::get_if<LoadFinished>(&i_event);
      return finished != nullptr && finished->run == i_run;
    });
  }

  // Whether any load has finished, without waiting.
  bool hasFinished() {
    for (Event& event : m_engine->drain()) {
      m_events.push_back(std::move(event));
    }
    return std::ranges::any_of(m_events, [](const Event& i_event) {
      return std::holds_alternative<LoadFinished>(i_event);
    });
  }

  const std::vector<Event>& events() const { return m_events; }

 private:
  std::counting_semaphore<> m_wake{0};  // used by m_engine
  std::unique_ptr<Engine> m_engine;
  std::vector<Event> m_events;
};

struct Totals {
  uint64_t rowCount =
      0U;  // of the log, as it last said, in the run asked about
  size_t answerCount = 0U;
  size_t wrongRows = 0U;
  size_t errorCount = 0U;
};

Totals totalsOf(const std::vector<Event>& i_events, const LogFiles& i_logs,
                const uint64_t i_run) {
  Totals totals;
  for (const Event& event : i_events) {
    if (const auto* const rows = std::get_if<PanelProgress>(&event)) {
      if (rows->run == i_run && rows->panel == PANEL_LOG) {
        totals.rowCount = rows->rowCount;
      }
    } else if (const auto* const ready = std::get_if<RowsReady>(&event)) {
      // Only rows of the log are the rows of the files at their place.
      if (ready->panel == PANEL_LOG) {
        ++totals.answerCount;
        totals.wrongRows += i_logs.wrongRows(*ready);
      }
    } else if (std::holds_alternative<EngineError>(event) ||
               std::holds_alternative<PanelError>(event)) {
      ++totals.errorCount;
    }
  }
  return totals;
}

// The layer of a search, as the app makes it: one filter on the whole line.
SetLayer searchOf(const std::string& i_pattern) {
  Predicate when;
  when.line = TextMatch{i_pattern, false};
  return SetLayer{LAYER_SEARCH,
                  {Filter{0U, FILTER_KIND_POSITIVE, true, when}},
                  LAYER_EXTENT_SHOWN};
}

SetLayer filtersOf(std::vector<Filter> i_filters) {
  return SetLayer{LAYER_FILTERS, std::move(i_filters), LAYER_EXTENT_ALL};
}

// A fetch of a different place each time.
FetchRows fetchNumber(const uint32_t i_number) {
  return FetchRows{uint64_t{i_number * 977U % 29000U}, 40U};
}

TEST_CASE("Threads: every row of a load is served with its content") {
  const LogFiles logs;
  platform::StdFileSystem files;
  platform::ThreadPool pool(4U);
  Wired panel(files, pool);

  panel.post(
      OpenFiles{ports::FileRefs::of(ports::VOLUME_ID_FILES, logs.paths())});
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
  HeldFileSystem files(logs.paths().back());
  platform::ThreadPool pool(4U);
  Wired panel(files, pool);

  panel.post(
      OpenFiles{ports::FileRefs::of(ports::VOLUME_ID_FILES, logs.paths())});
  uint32_t number = 0U;
  // The load cannot finish yet, so rows answered now are rows of a load under
  // way. Each answer brings the next fetch.
  REQUIRE(panel.waitFor([&](const Event& i_event) {
    panel.post(fetchNumber(number++));
    const auto* const ready = std::get_if<RowsReady>(&i_event);
    return ready != nullptr && !ready->rows.empty() &&
           ready->rowCount < logs.rowCount();
  }));
  files.release();
  // And on, while the rest is loaded.
  REQUIRE(panel.waitFor([&](const Event& i_event) {
    panel.post(fetchNumber(number++));
    return std::holds_alternative<LoadFinished>(i_event);
  }));

  const Totals totals = totalsOf(panel.events(), logs, 1U);
  CHECK(totals.rowCount == logs.rowCount());
  CHECK(totals.wrongRows == 0U);
  CHECK(totals.errorCount == 0U);
}

// Drops the rows whose line number ends in 7. With a second condition, a filter
// writes what it finds, so ThreadSanitizer would notice two threads using the
// same copy.
std::vector<Filter> withoutSevens() {
  Predicate sevens;
  sevens.levels = 1U << LOG_LEVEL_DEBUG;  // every line of the test
  sevens.message = TextMatch{"7$", false};
  return {Filter{1U, FILTER_KIND_NEGATIVE, true, sevens}};
}

TEST_CASE("Threads: filters changed during loads leave the newest right") {
  const LogFiles logs;
  platform::StdFileSystem files;
  platform::ThreadPool pool(4U);
  Wired panel(files, pool);
  panel.post(
      OpenFiles{ports::FileRefs::of(ports::VOLUME_ID_FILES, logs.paths())});

  // Each change makes the blocks loaded so far stale, and tasks of the load
  // and of the checks of blocks use filters of their own. No change starts a
  // load, and each gives the log a new view.
  uint64_t view = 0U;
  for (uint32_t round = 0U; round < 30U; ++round) {
    panel.post(
        filtersOf(round % 2U == 0U ? std::vector<Filter>{} : withoutSevens()));
    ++view;
    panel.post(fetchNumber(round));
    std::this_thread::sleep_for(std::chrono::microseconds(round * 150U));
  }
  panel.post(filtersOf(withoutSevens()));
  ++view;
  REQUIRE(panel.waitForSeen([view](const Event& i_event) {
    const auto* const done = std::get_if<PanelFinished>(&i_event);
    return done != nullptr && done->panel == PANEL_LOG && done->view == view;
  }));
  REQUIRE(panel.waitForEndOf(1U));
  std::vector<std::string> rows;
  uint64_t served = 0U;
  const uint64_t rowCount = logs.messagesNotEndingIn('7').size();
  while (served < rowCount) {
    panel.post(FetchRows{served, 1000U});
    REQUIRE(panel.waitFor([&](const Event& i_event) {
      const auto* const ready = std::get_if<RowsReady>(&i_event);
      if (ready == nullptr || ready->view != view ||
          ready->firstRow != served) {
        return false;
      }
      for (const Row& row : ready->rows) {
        const std::string_view message = RowText::of(row, row.message);
        rows.emplace_back(message);
      }
      served += ready->rows.size();
      return true;
    }));
  }

  CHECK(rows == logs.messagesNotEndingIn('7'));
  // One load, whatever the filters did.
  CHECK(std::ranges::all_of(panel.events(), [](const Event& i_event) {
    const auto* const progress = std::get_if<LoadProgress>(&i_event);
    return progress == nullptr || progress->run == 1U;
  }));
}

// What the search of this view last said it had found.
PanelProgress progressOf(const std::vector<Event>& i_events,
                         const uint64_t i_view) {
  PanelProgress last;
  for (const Event& event : i_events) {
    const auto* const progress = std::get_if<PanelProgress>(&event);
    if (progress != nullptr && progress->panel == PANEL_SEARCH &&
        progress->view == i_view) {
      last = *progress;
    }
  }
  return last;
}

TEST_CASE("Threads: searches replaced during a load leave the newest right") {
  const LogFiles logs;
  platform::StdFileSystem files;
  platform::ThreadPool pool(4U);
  Wired panel(files, pool);
  panel.post(
      OpenFiles{ports::FileRefs::of(ports::VOLUME_ID_FILES, logs.paths())});

  uint64_t view = 0U;
  for (uint32_t round = 0U; round < 30U; ++round) {
    panel.post(searchOf("3$"));
    ++view;
    panel.post(FetchRows{uint64_t{round} * 37U, 40U, 0U, PANEL_SEARCH});
    panel.post(fetchNumber(round));
    std::this_thread::sleep_for(std::chrono::microseconds(round * 150U));
    if (round % 5U == 0U) {
      panel.post(SetLayer{LAYER_SEARCH, {}, LAYER_EXTENT_ALL});
      ++view;
    }
  }
  REQUIRE(panel.waitForEndOf(1U));
  panel.post(searchOf("7$"));
  ++view;
  REQUIRE(panel.waitFor([view](const Event& i_event) {
    const auto* const done = std::get_if<PanelFinished>(&i_event);
    return done != nullptr && done->panel == PANEL_SEARCH && done->view == view;
  }));

  std::vector<std::string> expected;
  for (const std::string& message : logs.messages()) {
    if (message.ends_with('7')) {
      expected.push_back(message);
    }
  }
  std::vector<std::string> results;
  while (results.size() < expected.size()) {
    const uint64_t first = results.size();
    panel.post(FetchRows{first, 1000U, 0U, PANEL_SEARCH});
    REQUIRE(panel.waitFor([&results, view, first](const Event& i_event) {
      const auto* const ready = std::get_if<RowsReady>(&i_event);
      if (ready == nullptr || ready->panel != PANEL_SEARCH ||
          ready->view != view || ready->firstRow != first) {
        return false;
      }
      for (const Row& row : ready->rows) {
        results.emplace_back(RowText::of(row, row.message));
      }
      return true;
    }));
  }

  CHECK(results == expected);
  CHECK(progressOf(panel.events(), view).rowCount == expected.size());
  CHECK(progressOf(panel.events(), view).linesChecked == logs.rowCount());
  CHECK(totalsOf(panel.events(), logs, 1U).wrongRows == 0U);
  CHECK(std::ranges::none_of(panel.events(), [](const Event& i_event) {
    return std::holds_alternative<EngineError>(i_event) ||
           std::holds_alternative<PanelError>(i_event);
  }));
}

TEST_CASE("Threads: loads replaced at any moment leave the newest right") {
  const LogFiles logs;
  platform::StdFileSystem files;
  platform::ThreadPool pool(4U);
  Wired panel(files, pool);

  uint64_t run = 0U;
  for (uint32_t round = 0U; round < 30U; ++round) {
    panel.post(
        OpenFiles{ports::FileRefs::of(ports::VOLUME_ID_FILES, logs.paths())});
    ++run;
    panel.post(fetchNumber(round));
    std::this_thread::sleep_for(std::chrono::microseconds(round * 150U));
    if (round % 4U == 0U) {
      panel.post(CloseSession{});
      ++run;
    }
  }
  panel.post(
      OpenFiles{ports::FileRefs::of(ports::VOLUME_ID_FILES, logs.paths())});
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
  Wired keeper(files, pool);
  keeper.post(
      OpenFiles{ports::FileRefs::of(ports::VOLUME_ID_FILES, logs.paths())});

  // Most close while their tasks are queued or running on the shared pool.
  uint32_t closedMidLoad = 0U;
  for (uint32_t round = 0U; round < 30U; ++round) {
    Wired closing(files, pool);
    closing.post(
        OpenFiles{ports::FileRefs::of(ports::VOLUME_ID_FILES, logs.paths())});
    closing.post(searchOf("3$"));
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
    auto panel = std::make_unique<Wired>(files, pool);
    panel->post(
        OpenFiles{ports::FileRefs::of(ports::VOLUME_ID_FILES, logs.paths())});
    panel->post(searchOf("3$"));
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
