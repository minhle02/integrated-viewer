#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <memory>
#include <optional>
#include <semaphore>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "FakeDevices.h"
#include "InlineExecutor.h"
#include "MemoryFileSystem.h"
#include "iv/logcat/api/Engine.h"
#include "iv/logcat/engine/ThreadedEngine.h"
#include "iv/ports/FileRefs.h"

namespace iv::logcat {
namespace {

// Small enough that a file takes more than one block.
constexpr EngineSettings SETTINGS{256U, 3U};

// Long enough for a loaded machine, and short enough that a lost event fails
// the test instead of hanging it.
constexpr std::chrono::seconds PATIENCE{30};

// How long to listen for an event that must not come.
constexpr std::chrono::milliseconds QUIET{100};

// A log of i_lineCount rows, whose lines say which file they are in.
std::string makeLog(const std::string& i_name, const uint32_t i_lineCount) {
  std::string content;
  for (uint32_t line = 0U; line < i_lineCount; ++line) {
    content +=
        std::format("11-29 09:21:04.103  1  2 D Tag: {} {}\n", i_name, line);
  }
  return content;
}

// An engine, and what it has said so far.
class Rig {
 public:
  Rig(ports::FileSystem& i_files, ports::Executor& i_executor,
      ports::DeviceService* const i_devices = nullptr)
      : m_engine(std::make_unique<ThreadedEngine>(
            Ports{i_files, i_executor, i_devices}, SETTINGS,
            [this] { m_wake.release(); })) {}

  Engine& engine() { return *m_engine; }

  // Stops the engine. What it said stays.
  void destroyEngine() { m_engine.reset(); }

  // Collects events until i_done accepts one of them. False after PATIENCE.
  template <class Predicate>
  bool waitFor(const Predicate& i_done) {
    const auto deadline = std::chrono::steady_clock::now() + PATIENCE;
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

  bool waitForLoad() {
    return waitFor([](const Event& i_event) {
      return std::holds_alternative<LoadFinished>(i_event);
    });
  }

  // True if the engine wakes its owner within QUIET.
  bool wakesWithinQuiet() { return m_wake.try_acquire_for(QUIET); }

  const std::vector<Event>& events() const { return m_events; }

  // The row count of the newest PanelProgress of the log, if there is one.
  std::optional<uint64_t> lastRowCount() const {
    std::optional<uint64_t> count;
    for (const Event& event : m_events) {
      const auto* const changed = std::get_if<PanelProgress>(&event);
      if (changed != nullptr && changed->panel == PANEL_LOG) {
        count = changed->rowCount;
      }
    }
    return count;
  }

 private:
  std::counting_semaphore<> m_wake{0};  // used by m_engine
  std::unique_ptr<ThreadedEngine> m_engine;
  std::vector<Event> m_events;
};

// The rows the engine gives for the first i_count of its log.
std::vector<Row> fetchRows(Rig& i_rig, const uint32_t i_count) {
  REQUIRE(i_rig.engine().post(FetchRows{uint64_t{0}, i_count, 7U}).has_value());
  std::vector<Row> rows;
  REQUIRE(i_rig.waitFor([&rows](const Event& i_event) {
    const auto* const ready = std::get_if<RowsReady>(&i_event);
    if (ready == nullptr || ready->ticket != 7U) {
      return false;
    }
    rows = ready->rows;
    return true;
  }));
  return rows;
}

TEST_CASE("ThreadedEngine opens files through the interface") {
  MemoryFileSystem files;
  files.add("a.log", makeLog("a", 10U));
  InlineExecutor executor;
  Rig rig(files, executor);

  REQUIRE(rig.engine()
              .post(OpenFiles{
                  ports::FileRefs::of(ports::VOLUME_ID_FILES, {"a.log"})})
              .has_value());
  REQUIRE(rig.waitForLoad());

  CHECK(rig.lastRowCount() == std::optional<uint64_t>(10U));
  size_t counted = 0U;
  size_t finished = 0U;
  for (size_t index = 0U; index < rig.events().size(); ++index) {
    if (std::holds_alternative<PanelProgress>(rig.events()[index])) {
      counted = index;
    } else if (std::holds_alternative<LoadFinished>(rig.events()[index])) {
      finished = index;
    }
  }
  CHECK(counted < finished);

  const std::vector<Row> rows = fetchRows(rig, 10U);
  REQUIRE(rows.size() == 10U);
  CHECK(rows.front().line.ends_with("Tag: a 0"));
  CHECK(rows.back().line.ends_with("Tag: a 9"));
}

TEST_CASE("ThreadedEngine refuses a request that is wrong in itself") {
  MemoryFileSystem files;
  InlineExecutor executor;
  Rig rig(files, executor);
  const Filter blank{4U, FILTER_KIND_NEGATIVE, true, {}};

  const auto refused =
      rig.engine().post(SetLayer{LAYER_FILTERS, {blank}, LAYER_EXTENT_ALL});

  REQUIRE_FALSE(refused.has_value());
  CHECK(refused.error().filterId == std::optional<FilterId>(4U));
  CHECK(refused.error().error.code == base::ERROR_CODE_INVALID_ARGUMENT);
  CHECK_FALSE(rig.wakesWithinQuiet());
  CHECK(rig.engine().drain().empty());
}

TEST_CASE("ThreadedEngine wakes its owner when events wait") {
  MemoryFileSystem files;
  FakeDeviceService devices;
  InlineExecutor executor;
  Rig rig(files, executor, &devices);

  devices.tell({{{"abc", ports::DEVICE_STATUS_READY}}, std::nullopt});

  // Rig::waitFor looks at the events only after a wake.
  REQUIRE(rig.waitFor([](const Event& i_event) {
    return std::holds_alternative<DeviceList>(i_event);
  }));
  const auto* const list = std::get_if<DeviceList>(&rig.events().back());
  REQUIRE(list != nullptr);
  REQUIRE(list->devices.size() == 1U);
  CHECK(list->devices.front().serial == "abc");
}

TEST_CASE("ThreadedEngine engines do not share anything") {
  MemoryFileSystem files;
  files.add("a.log", makeLog("a", 10U));
  files.add("b.log", makeLog("b", 25U));
  InlineExecutor executor;
  Rig first(files, executor);
  Rig second(files, executor);

  REQUIRE(first.engine()
              .post(OpenFiles{
                  ports::FileRefs::of(ports::VOLUME_ID_FILES, {"a.log"})})
              .has_value());
  REQUIRE(second.engine()
              .post(OpenFiles{
                  ports::FileRefs::of(ports::VOLUME_ID_FILES, {"b.log"})})
              .has_value());
  REQUIRE(first.waitForLoad());
  REQUIRE(second.waitForLoad());

  CHECK(first.lastRowCount() == std::optional<uint64_t>(10U));
  CHECK(second.lastRowCount() == std::optional<uint64_t>(25U));
  const std::vector<Row> firstRows = fetchRows(first, 10U);
  const std::vector<Row> secondRows = fetchRows(second, 25U);
  REQUIRE(firstRows.size() == 10U);
  REQUIRE(secondRows.size() == 25U);
  CHECK(firstRows.back().line.ends_with("Tag: a 9"));
  CHECK(secondRows.back().line.ends_with("Tag: b 24"));
}

TEST_CASE("ThreadedEngine, destroyed while loading, leaves another engine be") {
  MemoryFileSystem files;
  files.add("a.log", makeLog("a", 40U));
  files.add("b.log", makeLog("b", 25U));
  InlineExecutor executor;
  executor.hold();
  auto doomed = std::make_unique<Rig>(files, executor);
  Rig other(files, executor);
  REQUIRE(doomed->engine()
              .post(OpenFiles{
                  ports::FileRefs::of(ports::VOLUME_ID_FILES, {"a.log"})})
              .has_value());
  REQUIRE(other.engine()
              .post(OpenFiles{
                  ports::FileRefs::of(ports::VOLUME_ID_FILES, {"b.log"})})
              .has_value());
  REQUIRE(executor.waitForWaiting(2U, PATIENCE));

  doomed.reset();
  executor.release();

  REQUIRE(other.waitForLoad());
  CHECK(other.lastRowCount() == std::optional<uint64_t>(25U));
  CHECK(fetchRows(other, 25U).size() == 25U);
}

TEST_CASE("ThreadedEngine stops promptly, and its late tasks post nowhere") {
  MemoryFileSystem files;
  files.add("a.log", makeLog("a", 40U));
  InlineExecutor executor;
  executor.hold();
  auto rig = std::make_unique<Rig>(files, executor);
  REQUIRE(rig->engine()
              .post(OpenFiles{
                  ports::FileRefs::of(ports::VOLUME_ID_FILES, {"a.log"})})
              .has_value());
  REQUIRE(executor.waitForWaiting(1U, PATIENCE));

  rig->destroyEngine();
  executor.release();

  // The tasks ran after the engine was gone. The sanitizers report any use of
  // what is gone.
  CHECK(executor.waitingCount() == 0U);
}

}  // namespace
}  // namespace iv::logcat
