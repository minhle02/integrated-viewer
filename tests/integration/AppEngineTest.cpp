// The app on its runtime, with the real engine, threads and files: what the
// desktop app will wire, without a window.

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <memory>
#include <random>
#include <semaphore>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

#include "iv/logcat/app/AppUpdate.h"
#include "iv/logcat/app/EngineSource.h"
#include "iv/logcat/app/LogcatEffects.h"
#include "iv/logcat/app/rows/RowList.h"
#include "iv/logcat/engine/InputManager.h"
#include "iv/logcat/engine/LooperThread.h"
#include "iv/logcat/engine/RowText.h"
#include "iv/logcat/engine/Session.h"
#include "iv/mvu/Runtime.h"
#include "iv/platform/StdFileSystem.h"
#include "iv/platform/ThreadPool.h"

namespace iv::logcat {
namespace {

// A user who chooses these files at once.
class Chooser final : public Host {
 public:
  void chooseFiles(FilesDone i_done) override { i_done(m_paths); }
  void willChoose(std::vector<std::filesystem::path> i_paths) {
    m_paths = std::move(i_paths);
  }

 private:
  std::vector<std::filesystem::path> m_paths;
};

class Viewer {
 public:
  Viewer() { m_thread.start(); }
  Viewer(const Viewer&) = delete;
  Viewer& operator=(const Viewer&) = delete;
  ~Viewer() {
    m_thread.shutdown();
    m_pool.shutdown();
  }

  void send(const FilesMsg& i_msg) {
    m_runtime.dispatch(ToFiles{i_msg});
    m_runtime.step();
  }

  void open(std::vector<std::filesystem::path> i_paths) {
    m_chooser.willChoose(std::move(i_paths));
    send(FilesBrowsePressed{});
    send(FilesOpenPressed{});
  }

  void send(const LogMsg& i_msg) {
    m_runtime.dispatch(ToLog{i_msg});
    m_runtime.step();
  }

  bool waitForLoad() {
    return waitFor([](const AppState& i_state) {
      return std::holds_alternative<FilesLoaded>(i_state.files.phase);
    });
  }

  // Steps until i_done accepts the state. False after 30 seconds.
  template <class Predicate>
  bool waitFor(const Predicate& i_done) {
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (std::chrono::steady_clock::now() < deadline) {
      m_runtime.step();
      if (i_done(state())) {
        return true;
      }
      static_cast<void>(m_wake.try_acquire_for(std::chrono::milliseconds(100)));
    }
    return false;
  }

  const AppState& state() const { return m_runtime.state(); }

 private:
  std::counting_semaphore<> m_wake{0};
  platform::StdFileSystem m_files;
  platform::ThreadPool m_pool{4U};
  std::shared_ptr<Looper> m_looper = std::make_shared<Looper>();
  Session m_session{Ports{m_files, m_pool}, m_looper, SessionSettings{},
                    [this] { m_wake.release(); }};
  InputManager m_input{*m_looper};
  LooperThread m_thread{*m_looper, m_session};
  Chooser m_chooser;
  LogcatEffects m_effects{m_input, m_chooser};
  EngineSource m_source{m_session};
  mvu::Runtime<AppUpdate> m_runtime{
      {}, m_effects, {m_source}, [this] { m_wake.release(); }};
};

std::filesystem::path sample() {
  return std::filesystem::path(IV_TEST_DATA) / "Sample.log";
}

// The newest progress, failing the test if there is none.
LoadProgress progressOf(const FilesState& i_state) {
  if (!i_state.progress) {
    throw std::logic_error("no progress");
  }
  return *i_state.progress;
}

TEST_CASE("App: files are chosen, opened and loaded") {
  Viewer viewer;
  viewer.open({sample(), sample()});
  REQUIRE(viewer.waitForLoad());
  const FilesState& files = viewer.state().files;
  REQUIRE(files.problems.empty());
  REQUIRE(progressOf(files).lineCount == 8U);
  // The app and the engine count loads the same.
  REQUIRE(progressOf(files).run == 1U);
  REQUIRE(viewer.state().run == 1U);
}

TEST_CASE("App: files opened one load after another stay in step") {
  Viewer viewer;
  viewer.open({sample()});
  viewer.open({sample(), sample()});
  viewer.send(FilesClosePressed{});
  viewer.open({sample(), sample().parent_path() / "missing.log"});
  REQUIRE(viewer.waitForLoad());
  const FilesState& files = viewer.state().files;
  REQUIRE(files.problems.size() == 1U);
  REQUIRE(files.problems.front().file == 1U);
  REQUIRE(progressOf(files).run == 4U);
  REQUIRE(viewer.state().run == 4U);
}

// A log of numbered lines on disk, removed when the test ends.
class NumberedLog {
 public:
  explicit NumberedLog(const uint32_t i_lineCount)
      : m_path(std::filesystem::temp_directory_path() /
               std::format("iv-app-{}.log", std::random_device{}())) {
    std::ofstream out(m_path, std::ios::binary);
    for (uint32_t line = 0U; line < i_lineCount; ++line) {
      out << std::format("11-29 09:21:04.103  1  2 D Tag: line {}\n", line);
    }
  }
  NumberedLog(const NumberedLog&) = delete;
  NumberedLog& operator=(const NumberedLog&) = delete;
  ~NumberedLog() {
    std::error_code ignored;
    std::filesystem::remove(m_path, ignored);
  }

  const std::filesystem::path& path() const { return m_path; }

 private:
  std::filesystem::path m_path;
};

// Whether every row of a range is held, with its own message.
bool holds(const RowListState& i_state, const uint64_t i_first,
           const uint64_t i_count) {
  for (uint64_t number = i_first; number < i_first + i_count; ++number) {
    const Row* const row = RowList::at(i_state, number);
    if (row == nullptr ||
        RowText::of(*row, row->message) != std::format("line {}", number)) {
      return false;
    }
  }
  return true;
}

TEST_CASE("App: the rows in view are fetched, wherever the log is scrolled") {
  const NumberedLog log(20'000U);
  Viewer viewer;
  viewer.open({log.path()});
  REQUIRE(viewer.waitForLoad());
  REQUIRE(viewer.state().log.rows.rowCount == 20'000U);

  for (const uint64_t first : {0U, 15'000U, 19'960U, 7U}) {
    CAPTURE(first);
    viewer.send(RowsReported{{{first, 0.0}, false}, {first, 40U}, {}});
    REQUIRE(viewer.waitFor([first](const AppState& i_state) {
      return holds(i_state.log.rows, first, 40U);
    }));
  }
}

}  // namespace
}  // namespace iv::logcat
