// Streaming as the web app runs it, under Node: the session's thread, a thread
// pool, the device service over the page's host, and the browser's file store,
// with a fake host and a fake file system. Only the test's thread checks
// anything.

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <semaphore>
#include <string>
#include <variant>
#include <vector>

#include "../../platform/web/OnMain.h"
#include "iv/bridge/LocalBridge.h"
#include "iv/device/AdbDeviceService.h"
#include "iv/logcat/api/Engine.h"
#include "iv/logcat/api/RowText.h"
#include "iv/logcat/capture/CaptureService.h"
#include "iv/logcat/engine/EngineSettings.h"
#include "iv/logcat/engine/Ports.h"
#include "iv/platform/BrowserTransport.h"
#include "iv/platform/OpfsTempFileStore.h"
#include "iv/platform/ProgramLoop.h"
#include "iv/platform/RoutedFileSystem.h"
#include "iv/platform/StdFileSystem.h"
#include "iv/platform/ThreadPool.h"

// In FakeAdbHost.js and FakeOpfs.js.
extern "C" {
void ivTestAddAdbHost(const uint32_t i_lines);
void ivTestUseFakeOpfs();
}

namespace iv::logcat {
namespace {

// Small enough that the stream takes many blocks.
constexpr EngineSettings SETTINGS{4096U, 4U};
constexpr uint32_t LINE_COUNT = 5000U;
constexpr std::chrono::seconds PATIENCE{60};

// What has been heard from the session.
struct Heard {
  std::vector<ports::Device> devices;
  std::optional<StreamChanged> stream;
  uint64_t view = 0U;  // of the log panel, at the last count
  uint64_t rowCount = 0U;
  std::vector<Row> rows;
  uint32_t errorCount = 0U;
};

// Of the last news of the stream, and STREAM_STATUS_MAX before any.
StreamStatus statusOf(const Heard& i_heard) {
  return i_heard.stream ? i_heard.stream->status : STREAM_STATUS_MAX;
}

// The device loop of the web, which lives on the main thread: it is made,
// started and ended there.
class MainLoop {
 public:
  MainLoop() {
    platform::onMain(
        [this] { m_loop = platform::ProgramLoop::make().value(); });
  }
  MainLoop(const MainLoop&) = delete;
  MainLoop& operator=(const MainLoop&) = delete;
  MainLoop(MainLoop&&) = delete;
  MainLoop& operator=(MainLoop&&) = delete;
  ~MainLoop() {
    platform::onMain([this] {
      m_running.reset();
      m_loop.reset();
    });
  }

  io::Router& router() { return m_loop->router(); }
  void start() {
    platform::onMain([this] { m_running.emplace(m_loop->start()); });
  }
  void stop() {
    platform::onMain([this] { m_running.reset(); });
  }

 private:
  std::unique_ptr<platform::ProgramLoop> m_loop;
  std::optional<platform::ProgramLoop::Running> m_running;
};

// A session on its own thread, wired as the web app wires it.
class Viewer {
 public:
  Viewer()
      : m_transport(platform::BrowserTimes{}),
        m_devices(m_loop.router(), m_transport, device::AdbTimes{}),
        m_captures("temp-live-run", "logcat"),
        m_pool(3U),
        m_streamer(m_loop.router(), m_devices, m_captures,
                   [this] { m_wake.release(); }),
        m_engine(bridge::LocalBridge::connect(
            Ports{m_routed, m_pool, &m_streamer}, SETTINGS,
            [this] { m_wake.release(); })) {
    // Before anything is opened.
    m_routed.route(ports::VOLUME_ID_FILES, m_files);
    m_routed.route(ports::VOLUME_ID_CAPTURES, m_captures);
    m_loop.start();
  }
  Viewer(const Viewer&) = delete;
  Viewer& operator=(const Viewer&) = delete;
  ~Viewer() {
    m_engine.reset();
    m_pool.shutdown();
    m_loop.stop();  // before the device service ends
  }

  template <class Request>
  bool post(Request i_request) {
    return m_engine->post(std::move(i_request)).has_value();
  }

  void start(const std::string& i_serial) {
    m_streamer.start({i_serial, 1U, {}});
  }
  void stop() { m_streamer.stop(); }

  // Listens until i_done, or gives up.
  template <class Done>
  bool until(Heard& o_heard, const Done& i_done) {
    const auto deadline = std::chrono::steady_clock::now() + PATIENCE;
    while (!i_done(o_heard) && std::chrono::steady_clock::now() < deadline) {
      [[maybe_unused]] const bool woken =
          m_wake.try_acquire_for(std::chrono::milliseconds(20));
      // As the app does: the capture is opened once it is made.
      for (StreamEvent& event : m_streamer.drain()) {
        if (auto* const list = std::get_if<DeviceList>(&event)) {
          o_heard.devices = std::move(list->devices);
        } else if (auto* const change = std::get_if<StreamChanged>(&event)) {
          if (change->status == STREAM_STATUS_STARTING &&
              !post(OpenFiles{{change->file}})) {
            ++o_heard.errorCount;
          }
          o_heard.stream = std::move(*change);
        }
      }
      for (Event& event : m_engine->drain()) {
        hear(std::move(event), o_heard);
      }
    }
    return i_done(o_heard);
  }

 private:
  static void hear(Event i_event, Heard& o_heard) {
    if (const auto* const counted = std::get_if<PanelProgress>(&i_event);
        counted != nullptr && counted->panel == PANEL_LOG) {
      o_heard.view = counted->view;
      o_heard.rowCount = counted->rowCount;
    } else if (auto* const ready = std::get_if<RowsReady>(&i_event)) {
      o_heard.rows = std::move(ready->rows);
    } else if (std::holds_alternative<EngineError>(i_event)) {
      ++o_heard.errorCount;
    }
  }

  platform::StdFileSystem m_files;  // for opened files, of which there are none
  platform::BrowserTransport m_transport;
  MainLoop m_loop;
  device::AdbDeviceService m_devices;
  platform::OpfsTempFileStore m_captures;
  platform::RoutedFileSystem m_routed;
  platform::ThreadPool m_pool;
  std::counting_semaphore<> m_wake{0};
  CaptureService m_streamer;  // before the engine, which follows its files
  std::unique_ptr<Engine> m_engine;
};

TEST_CASE("A device's log streams through the page into the browser's files") {
  ivTestAddAdbHost(LINE_COUNT);
  ivTestUseFakeOpfs();
  Viewer viewer;
  Heard heard;

  REQUIRE(viewer.until(heard, [](const Heard& i_heard) {
    return i_heard.devices.size() == 2U;
  }));
  CHECK(heard.devices.front().serial == "good");
  CHECK(heard.devices.front().status == ports::DEVICE_STATUS_READY);

  viewer.start("good");
  REQUIRE(viewer.until(heard, [](const Heard& i_heard) {
    return i_heard.rowCount == LINE_COUNT;
  }));
  // Without news, this stays as made, which is not running.
  const StreamChanged running = heard.stream.value_or(StreamChanged{});
  CHECK(running.status == STREAM_STATUS_RUNNING);
  CHECK(running.file.volume == ports::VOLUME_ID_CAPTURES);
  CHECK(running.file.path.parent_path() == "temp-live-run");

  // New filters recheck the capture in place, while it is still being written:
  // the log panel is rebuilt as a new view of the same run.
  Predicate when;
  when.message = TextMatch{"7$", false};
  const uint64_t view = heard.view;
  REQUIRE(viewer.post(
      SetLayer{LAYER_FILTERS, {Filter{1U, FILTER_KIND_NEGATIVE, true, when}}}));
  constexpr uint64_t SHOWN = LINE_COUNT - (LINE_COUNT / 10U);
  REQUIRE(viewer.until(heard, [view](const Heard& i_heard) {
    return i_heard.view > view && i_heard.rowCount == SHOWN;
  }));

  viewer.stop();
  REQUIRE(viewer.until(heard, [](const Heard& i_heard) {
    return statusOf(i_heard) == STREAM_STATUS_STOPPED;
  }));
  CHECK_FALSE(heard.stream.value_or(StreamChanged{}).error.has_value());

  // The capture stays, and is read once its writer is gone.
  REQUIRE(viewer.post(FetchRows{uint64_t{0}, 10000U, 1U}));
  REQUIRE(viewer.until(heard, [](const Heard& i_heard) {
    return i_heard.rows.size() == SHOWN;
  }));
  CHECK(RowText::of(heard.rows.back(), heard.rows.back().message) ==
        std::format("line {}", LINE_COUNT - 1U));
  CHECK(heard.errorCount == 0U);
}

TEST_CASE("A device's log that ends is reported, with why") {
  ivTestAddAdbHost(LINE_COUNT);
  ivTestUseFakeOpfs();
  Viewer viewer;
  Heard heard;
  REQUIRE(viewer.until(
      heard, [](const Heard& i_heard) { return !i_heard.devices.empty(); }));

  viewer.start("gone");
  REQUIRE(viewer.until(heard, [](const Heard& i_heard) {
    return statusOf(i_heard) == STREAM_STATUS_STOPPED;
  }));

  const StreamChanged stopped = heard.stream.value_or(StreamChanged{});
  CHECK(stopped.error.value_or(base::Error{}).message ==
        "the device's log ended");
}

}  // namespace
}  // namespace iv::logcat
