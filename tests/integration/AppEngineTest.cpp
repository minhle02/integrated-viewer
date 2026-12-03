// The app on its runtime, with the real engine, threads and files: what the
// desktop app will wire, without a window.

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <filesystem>
#include <memory>
#include <semaphore>
#include <stdexcept>
#include <utility>
#include <variant>
#include <vector>

#include "iv/logcat/app/AppUpdate.h"
#include "iv/logcat/app/EngineSource.h"
#include "iv/logcat/app/LogcatEffects.h"
#include "iv/logcat/engine/InputManager.h"
#include "iv/logcat/engine/LooperThread.h"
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

  // Steps until the load is over. False after 30 seconds.
  bool waitForLoad() {
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (std::chrono::steady_clock::now() < deadline) {
      m_runtime.step();
      if (std::holds_alternative<FilesLoaded>(state().files.phase)) {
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

}  // namespace
}  // namespace iv::logcat
