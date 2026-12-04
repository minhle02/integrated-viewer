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

#include "iv/device/AdbDeviceService.h"
#include "iv/logcat/engine/InputManager.h"
#include "iv/logcat/engine/LooperThread.h"
#include "iv/logcat/engine/RowText.h"
#include "iv/logcat/engine/Session.h"
#include "iv/platform/BrowserTransport.h"
#include "iv/platform/OpfsTempFileStore.h"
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
constexpr SessionSettings SETTINGS{4096U, 4U};
constexpr uint32_t LINE_COUNT = 5000U;
constexpr std::chrono::seconds PATIENCE{60};

// What has been heard from the session.
struct Heard {
  std::vector<ports::Device> devices;
  std::optional<StreamChanged> stream;
  uint64_t run = 0U;  // of the last count
  uint64_t rowCount = 0U;
  std::vector<Row> rows;
  uint32_t errorCount = 0U;
};

// Of the last news of the stream, and STREAM_STATUS_MAX before any.
StreamStatus statusOf(const Heard& i_heard) {
  return i_heard.stream ? i_heard.stream->status : STREAM_STATUS_MAX;
}

// A session on its own thread, wired as the web app wires it.
class Viewer {
 public:
  Viewer()
      : m_transport(platform::BrowserTimes{}),
        m_devices(m_transport, device::AdbTimes{}),
        m_captures("temp-live-run", "logcat"),
        m_pool(3U),
        m_looper(std::make_shared<Looper>()),
        m_session(Ports{m_files, m_pool, &m_devices, &m_captures}, m_looper,
                  SETTINGS, [this] { m_wake.release(); }),
        m_input(*m_looper),
        m_thread(*m_looper, m_session) {
    m_thread.start();
  }
  Viewer(const Viewer&) = delete;
  Viewer& operator=(const Viewer&) = delete;
  ~Viewer() {
    m_thread.shutdown();
    m_pool.shutdown();
  }

  template <class Request>
  bool post(Request i_request) {
    return m_input.post(std::move(i_request)).has_value();
  }

  // Listens until i_done, or gives up.
  template <class Done>
  bool until(Heard& o_heard, const Done& i_done) {
    const auto deadline = std::chrono::steady_clock::now() + PATIENCE;
    while (!i_done(o_heard) && std::chrono::steady_clock::now() < deadline) {
      [[maybe_unused]] const bool woken =
          m_wake.try_acquire_for(std::chrono::milliseconds(20));
      for (Event& event : m_session.drain()) {
        hear(std::move(event), o_heard);
      }
    }
    return i_done(o_heard);
  }

 private:
  static void hear(Event i_event, Heard& o_heard) {
    if (auto* const list = std::get_if<DeviceList>(&i_event)) {
      o_heard.devices = std::move(list->devices);
    } else if (auto* const change = std::get_if<StreamChanged>(&i_event)) {
      o_heard.stream = std::move(*change);
    } else if (const auto* const counted =
                   std::get_if<RowCountChanged>(&i_event)) {
      o_heard.run = counted->run;
      o_heard.rowCount = counted->rowCount;
    } else if (auto* const ready = std::get_if<RowsReady>(&i_event)) {
      o_heard.rows = std::move(ready->rows);
    } else if (std::holds_alternative<EngineError>(i_event)) {
      ++o_heard.errorCount;
    }
  }

  platform::StdFileSystem m_files;  // for opened files, of which there are none
  platform::BrowserTransport m_transport;
  device::AdbDeviceService m_devices;
  platform::OpfsTempFileStore m_captures;
  platform::ThreadPool m_pool;
  std::shared_ptr<Looper> m_looper;
  std::counting_semaphore<> m_wake{0};
  Session m_session;
  InputManager m_input;
  LooperThread m_thread;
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

  REQUIRE(viewer.post(StartStream{"good"}));
  REQUIRE(viewer.until(heard, [](const Heard& i_heard) {
    return i_heard.rowCount == LINE_COUNT;
  }));
  // Without news, this stays as made, which is not running.
  const StreamChanged running = heard.stream.value_or(StreamChanged{});
  CHECK(running.status == STREAM_STATUS_RUNNING);
  CHECK(running.file.parent_path() == "temp-live-run");

  // New filters read the capture again, while it is still being written.
  Predicate when;
  when.message = TextMatch{"7$", false};
  FilterSet filters;
  filters.filters.push_back(Filter{1U, FILTER_KIND_NEGATIVE, true, when});
  const uint64_t run = heard.run;
  REQUIRE(viewer.post(SetFilters{filters}));
  constexpr uint64_t SHOWN = LINE_COUNT - (LINE_COUNT / 10U);
  REQUIRE(viewer.until(heard, [run](const Heard& i_heard) {
    return i_heard.run > run && i_heard.rowCount == SHOWN;
  }));

  REQUIRE(viewer.post(StopStream{}));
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

  REQUIRE(viewer.post(StartStream{"gone"}));
  REQUIRE(viewer.until(heard, [](const Heard& i_heard) {
    return statusOf(i_heard) == STREAM_STATUS_STOPPED;
  }));

  const StreamChanged stopped = heard.stream.value_or(StreamChanged{});
  CHECK(stopped.error.value_or(base::Error{}).message ==
        "the device's log ended");
}

}  // namespace
}  // namespace iv::logcat
