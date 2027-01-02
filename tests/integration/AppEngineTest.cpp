// The app on its runtime, with the real engine, threads and files: what the
// desktop app will wire, without a window. Natively, each test also runs with
// the engine at the other end of a connection, as the web app reaches a host's:
// everything it checks must hold through the wire too.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <memory>
#include <optional>
#include <random>
#include <semaphore>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

#include "iv/bridge/LocalBridge.h"
#include "iv/logcat/api/Engine.h"
#include "iv/logcat/api/RowText.h"
#include "iv/logcat/app/AppUpdate.h"
#include "iv/logcat/app/EngineSource.h"
#include "iv/logcat/app/LogcatEffects.h"
#include "iv/logcat/app/rows/RowList.h"
#include "iv/logcat/engine/EngineSettings.h"
#include "iv/logcat/engine/Ports.h"
#include "iv/mvu/Runtime.h"
#include "iv/platform/StdFileSystem.h"
#include "iv/platform/ThreadPool.h"
#include "iv/ports/FileRefs.h"

#ifdef IV_TEST_REMOTE
#include "RemoteRig.h"
#include "iv/bridge/EngineSwitch.h"
#endif

namespace iv::logcat {
namespace {

// Where the app's engine runs.
enum EngineKind : uint8_t {
  ENGINE_KIND_LOCAL = 0,  // in this process, through LocalBridge
  ENGINE_KIND_REMOTE,     // a host's, through RpcBridge and the wire
  ENGINE_KIND_SWITCHED,   // both, behind EngineSwitch: a host's to start with
};

// The kinds this build can run.
std::vector<EngineKind> engineKinds() {
#ifdef IV_TEST_REMOTE
  return {ENGINE_KIND_LOCAL, ENGINE_KIND_REMOTE, ENGINE_KIND_SWITCHED};
#else
  return {ENGINE_KIND_LOCAL};
#endif
}

// Each test runs once for each kind.
#define IV_EACH_ENGINE_KIND GENERATE(from_range(engineKinds()))

// A user who chooses these files at once.
class Chooser final : public Host {
 public:
  void chooseFiles(FilesDone i_done) override {
    i_done(ports::FileRefs::of(m_volume, m_paths));
  }
  void setClipboard(const std::string& i_text) override {
    m_clipboard = i_text;
  }
  // The files of a remote engine's host are its own volume.
  void willChoose(std::vector<std::filesystem::path> i_paths,
                  const ports::VolumeId i_volume) {
    m_paths = std::move(i_paths);
    m_volume = i_volume;
  }
  const std::string& clipboard() const { return m_clipboard; }

 private:
  std::vector<std::filesystem::path> m_paths;
  ports::VolumeId m_volume = ports::VOLUME_ID_FILES;
  std::string m_clipboard;
};

class Viewer {
 public:
  explicit Viewer(const EngineKind i_kind) : m_engine(makeEngine(i_kind)) {}
  Viewer(const Viewer&) = delete;
  Viewer& operator=(const Viewer&) = delete;
  ~Viewer() {
    m_engine.reset();
#ifdef IV_TEST_REMOTE
    m_local.reset();
    m_remote.reset();
#endif
    m_pool.shutdown();
  }

  void send(const FilesMsg& i_msg) {
    m_runtime.dispatch(ToFiles{i_msg});
    m_runtime.step();
  }

  // The volume the files are to be chosen on: of a remote engine, they are
  // served first.
  ports::VolumeId serve(
      [[maybe_unused]] const std::vector<std::filesystem::path>& i_paths) {
#ifdef IV_TEST_REMOTE
    if (m_remote && !m_opensLocal) {
      m_remote->serve(i_paths);
      return ports::VOLUME_ID_HOST;
    }
#endif
    return ports::VOLUME_ID_FILES;
  }

  void open(std::vector<std::filesystem::path> i_paths) {
    const ports::VolumeId volume = serve(i_paths);
    m_chooser.willChoose(std::move(i_paths), volume);
    send(FilesBrowsePressed{});
    send(FilesOpenPressed{});
  }

  // Of two engines, whether the local one reads what is opened from now on.
  void openLocal([[maybe_unused]] const bool i_local) {
#ifdef IV_TEST_REMOTE
    m_opensLocal = i_local;
#endif
  }

  void send(const FiltersMsg& i_msg) {
    m_runtime.dispatch(ToFilters{i_msg});
    m_runtime.step();
  }

  void send(const SearchMsg& i_msg) {
    m_runtime.dispatch(ToSearch{i_msg});
    m_runtime.step();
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
  const std::string& clipboard() const { return m_chooser.clipboard(); }

 private:
  std::shared_ptr<Engine> makeEngine(const EngineKind i_kind) {
    const auto wake = [this] { m_wake.release(); };
#ifdef IV_TEST_REMOTE
    if (i_kind == ENGINE_KIND_REMOTE) {
      m_remote = std::make_shared<RemoteRig>(wake);
      // The engine keeps the rig alive, and goes with it.
      return {m_remote, &m_remote->engine()};
    }
    if (i_kind == ENGINE_KIND_SWITCHED) {
      m_remote = std::make_shared<RemoteRig>(wake);
      m_local = bridge::LocalBridge::connect(Ports{m_files, m_pool},
                                             EngineSettings{}, wake);
      auto engines = std::make_shared<bridge::EngineSwitch>(*m_local, wake);
      engines->setRemote(m_remote->engine());
      return engines;
    }
#endif
    static_cast<void>(i_kind);
    return bridge::LocalBridge::connect(Ports{m_files, m_pool},
                                        EngineSettings{}, wake);
  }

  std::counting_semaphore<> m_wake{0};
  platform::StdFileSystem m_files;
  platform::ThreadPool m_pool{4U};
#ifdef IV_TEST_REMOTE
  std::shared_ptr<RemoteRig> m_remote;
  std::shared_ptr<Engine> m_local;
  bool m_opensLocal = false;
#endif
  std::shared_ptr<Engine> m_engine;
  Chooser m_chooser;
  const Volumes m_volumes;  // none: files are only chosen
  LogcatEffects m_effects{*m_engine, m_chooser, m_volumes};
  EngineSource m_source{*m_engine};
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
  Viewer viewer(IV_EACH_ENGINE_KIND);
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
  Viewer viewer(IV_EACH_ENGINE_KIND);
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
      out << std::format("11-29 09:21:04.103     1     2 D {:<8}: line {}\n",
                         line % 2U == 0U ? "Even" : "Odd", line);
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
  Viewer viewer(IV_EACH_ENGINE_KIND);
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

// A row of the log, and the line of the file expected there.
struct Place {
  uint64_t row = 0U;
  uint64_t line = 0U;
};

// Whether the row is held and says it is that line.
bool isAt(const AppState& i_state, const Place& i_place) {
  const Row* const row = RowList::at(i_state.log.rows, i_place.row);
  return row != nullptr && RowText::of(*row, row->message) ==
                               std::format("line {}", i_place.line);
}

// A filter that hides the lines of a tag.
FilterAdded hiding(const std::string& i_tag) {
  FilterItem item;
  item.filter.kind = FILTER_KIND_NEGATIVE;
  item.filter.when.tag = TextMatch{i_tag, false};
  return {item};
}

TEST_CASE("App: new filters keep the line that was at the top") {
  const NumberedLog log(20'000U);
  Viewer viewer(IV_EACH_ENGINE_KIND);
  viewer.open({log.path()});
  REQUIRE(viewer.waitForLoad());
  viewer.send(RowsReported{{{5001U, 0.0}, false}, {5001U, 40U}, {}});
  REQUIRE(viewer.waitFor(
      [](const AppState& i_state) { return isAt(i_state, {5001U, 5001U}); }));

  // Line 5001 is hidden by this, so the next one takes its place.
  viewer.send(hiding("^Odd$"));
  viewer.send(FiltersApplyPressed{});
  REQUIRE(viewer.waitFor([](const AppState& i_state) {
    return i_state.log.rows.scroll.position.row == 2501U &&
           isAt(i_state, {2501U, 5002U});
  }));
  REQUIRE(viewer.waitFor([](const AppState& i_state) {
    return !i_state.log.building && i_state.log.rows.rowCount == 10'000U;
  }));
  // New filters start no load, and the app and the engine count the same.
  REQUIRE(progressOf(viewer.state().files).run == 1U);
  REQUIRE(viewer.state().run == 1U);
  REQUIRE(std::holds_alternative<FilesLoaded>(viewer.state().files.phase));
}

#ifdef IV_TEST_REMOTE
TEST_CASE("App: a log of a host and a local one take turns, with the filters") {
  const NumberedLog log(20'000U);
  Viewer viewer(ENGINE_KIND_SWITCHED);
  viewer.send(hiding("^Odd$"));
  viewer.send(FiltersApplyPressed{});
  uint64_t run = 0U;
  for (const bool local : {false, true, true, false, true}) {
    viewer.openLocal(local);
    viewer.open({log.path()});
    ++run;
    REQUIRE(viewer.waitForLoad());
    viewer.send(RowsReported{{{2501U, 0.0}, false}, {2501U, 40U}, {}});
    REQUIRE(viewer.waitFor([](const AppState& i_state) {
      return i_state.log.rows.rowCount == 10'000U &&
             isAt(i_state, {2501U, 5002U});
    }));
    REQUIRE(progressOf(viewer.state().files).run == run);
    REQUIRE(viewer.state().run == run);
  }
}
#endif

TEST_CASE("App: a filter the engine refuses is said which, and harms nothing") {
  const NumberedLog log(100U);
  Viewer viewer(IV_EACH_ENGINE_KIND);
  viewer.open({log.path()});
  REQUIRE(viewer.waitForLoad());
  viewer.send(hiding("("));
  viewer.send(FiltersApplyPressed{});

  const auto* const rejected =
      std::get_if<FiltersRejected>(&viewer.state().filters.phase);
  REQUIRE(rejected != nullptr);
  REQUIRE(rejected->error.filterId == std::optional<FilterId>(1U));
  REQUIRE(viewer.state().run == 1U);
  REQUIRE(viewer.state().log.rows.rowCount == 100U);
}

// Enters a pattern, presses Enter, and waits for the search to end. The pattern
// is a regular expression, as a few of the tests below need.
bool searchFor(Viewer& i_viewer, const std::string& i_pattern) {
  i_viewer.send(SearchRegexSet{true});
  i_viewer.send(SearchEdited{{i_pattern, false}});
  i_viewer.send(SearchPressed{});
  return i_viewer.waitFor([](const AppState& i_state) {
    return std::holds_alternative<SearchDone>(i_state.search.phase);
  });
}

TEST_CASE("App: a search of words reads punctuation as separators") {
  const NumberedLog log(20'000U);
  Viewer viewer(IV_EACH_ENGINE_KIND);
  viewer.open({log.path()});
  REQUIRE(viewer.waitForLoad());

  // Not a regular expression: the "." and "$" end words. The words "line" and
  // "1500" are found in line 1500, and at the start of lines 15000 to 15009.
  viewer.send(SearchEdited{{"line 1500.$", false}});
  viewer.send(SearchPressed{});
  REQUIRE(viewer.waitFor([](const AppState& i_state) {
    return std::holds_alternative<SearchDone>(i_state.search.phase);
  }));
  REQUIRE(!viewer.state().search.refusal.has_value());
  REQUIRE(viewer.state().search.results.rowCount == 11U);

  // A bracket that would be an error as a regular expression ends a word.
  viewer.send(SearchEdited{{"line (1", false}});
  viewer.send(SearchPressed{});
  REQUIRE(viewer.waitFor([](const AppState& i_state) {
    return std::holds_alternative<SearchDone>(i_state.search.phase);
  }));
  REQUIRE(!viewer.state().search.refusal.has_value());

  // As a regular expression the same text finds the ten lines 15000 to 15009.
  REQUIRE(searchFor(viewer, "line 1500.$"));
  REQUIRE(viewer.state().search.results.rowCount == 10U);
}

TEST_CASE("App: a search lists its lines, and a pressed one is shown") {
  const NumberedLog log(20'000U);
  Viewer viewer(IV_EACH_ENGINE_KIND);
  viewer.open({log.path()});
  REQUIRE(viewer.waitForLoad());
  REQUIRE(searchFor(viewer, "line 150[0-9][0-9]$"));
  REQUIRE(viewer.state().search.results.rowCount == 100U);

  viewer.send(SearchRows{RowsReported{{}, {0U, 40U}, {}}});
  REQUIRE(viewer.waitFor([](const AppState& i_state) {
    return RowList::at(i_state.search.results, 39U) != nullptr;
  }));
  viewer.send(SearchResultPressed{30U});
  REQUIRE(viewer.waitFor([](const AppState& i_state) {
    return isAt(i_state, {15'030U, 15'030U}) && i_state.log.detail;
  }));
  REQUIRE(viewer.state().log.rows.jumpTo == std::optional<uint64_t>(15'030U));
  const std::optional<LogDetail>& detail = viewer.state().log.detail;
  REQUIRE(detail.value_or(LogDetail{}).row == 15'030U);

  // A refused pattern leaves the results, and the next one replaces them.
  viewer.send(SearchEdited{{"(", false}});
  viewer.send(SearchPressed{});
  REQUIRE(viewer.state().search.refusal.has_value());
  REQUIRE(viewer.state().search.results.rowCount == 100U);
  REQUIRE(searchFor(viewer, "line 7$"));
  REQUIRE(viewer.state().search.results.rowCount == 1U);

  // New filters search again over the lines the log has now: line 7 is gone.
  viewer.send(hiding("^Odd$"));
  viewer.send(FiltersApplyPressed{});
  REQUIRE(viewer.waitFor([](const AppState& i_state) {
    return std::holds_alternative<SearchDone>(i_state.search.phase) &&
           !i_state.log.building;
  }));
  REQUIRE(viewer.state().search.pattern.pattern == "line 7$");
  REQUIRE(viewer.state().search.results.rowCount == 0U);
  REQUIRE(searchFor(viewer, "line 1[0-9]$"));
  REQUIRE(viewer.state().search.results.rowCount == 5U);
}

// Lines of the log file, one after another.
struct Lines {
  uint32_t first = 0U;
  uint32_t last = 0U;
};

// Those lines as the file has them.
std::string written(const Lines& i_lines) {
  std::string text;
  for (uint32_t line = i_lines.first; line <= i_lines.last; ++line) {
    text += std::format("{}11-29 09:21:04.103     1     2 D {:<8}: line {}",
                        text.empty() ? "" : "\n",
                        line % 2U == 0U ? "Even" : "Odd", line);
  }
  return text;
}

TEST_CASE("App: a selection is copied, also lines that were never shown") {
  const NumberedLog log(20'000U);
  Viewer viewer(IV_EACH_ENGINE_KIND);
  viewer.open({log.path()});
  REQUIRE(viewer.waitForLoad());
  viewer.send(RowsReported{{{0U, 0.0}, false}, {0U, 40U}, {}});
  REQUIRE(viewer.waitFor(
      [](const AppState& i_state) { return isAt(i_state, {10U, 10U}); }));
  // From a row on screen to one 3000 rows down, which Shift-click reaches.
  viewer.send(RowsReported{
      {{3000U, 0.0}, false}, {3000U, 40U}, ui::TableSelection{10U, 3010U}});
  viewer.send(RowsCopyPressed{{{10U, 3001U}}});
  REQUIRE(viewer.waitFor([](const AppState& i_state) {
    return std::holds_alternative<CopyDone>(i_state.copy.phase);
  }));
  REQUIRE(viewer.clipboard() == written({10U, 3010U}));

  // The same of search results.
  REQUIRE(searchFor(viewer, "line 150[0-9][0-9]$"));
  viewer.send(SearchRows{RowsCopyPressed{{{5U, 3U}}}});
  REQUIRE(viewer.waitFor([](const AppState& i_state) {
    const auto* const done = std::get_if<CopyDone>(&i_state.copy.phase);
    return done != nullptr && done->lineCount == 3U;
  }));
  REQUIRE(viewer.clipboard() == written({15'005U, 15'007U}));
}

}  // namespace
}  // namespace iv::logcat
