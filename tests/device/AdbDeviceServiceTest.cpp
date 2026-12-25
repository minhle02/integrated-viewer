#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../io/FakeReactor.h"
#include "iv/base/Looper.h"
#include "iv/device/AdbDeviceService.h"
#include "iv/device/DeviceWatchUpdate.h"
#include "iv/io/Envelope.h"
#include "iv/io/Router.h"
#include "iv/ports/Executor.h"

namespace iv::device {
namespace {

constexpr AdbTimes TIMES{std::chrono::milliseconds(1),
                         std::chrono::milliseconds(4),
                         std::chrono::milliseconds(2000)};

// What one connection to the server says, and what was written to it. The test
// holds it too, to add to it and to look at it.
class Script {
 public:
  // Reads give these chunks, one a read.
  explicit Script(std::vector<std::string> i_chunks)
      : m_chunks(i_chunks.begin(), i_chunks.end()) {}

  void add(std::string i_chunk) {
    {
      const std::lock_guard lock(m_mutex);
      m_chunks.push_back(std::move(i_chunk));
    }
    m_changed.notify_all();
  }

  // After the chunks, the connection is closed.
  void close() {
    {
      const std::lock_guard lock(m_mutex);
      m_closed = true;
    }
    m_changed.notify_all();
  }

  std::string written() {
    const std::lock_guard lock(m_mutex);
    return m_written;
  }

  std::expected<base::ReadResult, base::Error> read(
      const std::span<std::byte> o_buffer,
      const std::chrono::milliseconds i_timeout) {
    std::unique_lock lock(m_mutex);
    m_changed.wait_for(lock, i_timeout,
                       [this] { return m_closed || !m_chunks.empty(); });
    // This runs on the service's threads, where Catch cannot check anything.
    if (!m_chunks.empty()) {
      std::string& chunk = m_chunks.front();
      const size_t count = std::min(chunk.size(), o_buffer.size());
      std::ranges::copy(std::as_bytes(std::span(chunk)).first(count),
                        o_buffer.begin());
      chunk.erase(0U, count);
      if (chunk.empty()) {
        m_chunks.pop_front();
      }
      return base::ReadResult{base::READ_STATE_DATA, count};
    }
    return base::ReadResult{
        m_closed ? base::READ_STATE_END : base::READ_STATE_TIMEOUT, 0U};
  }

  void write(const std::span<const std::byte> i_bytes) {
    const std::lock_guard lock(m_mutex);
    for (const std::byte byte : i_bytes) {
      m_written.push_back(static_cast<char>(byte));
    }
  }

 private:
  std::mutex m_mutex;
  std::condition_variable m_changed;
  std::deque<std::string> m_chunks;
  std::string m_written;
  bool m_closed = false;
};

class FakeStream final : public adb::Stream {
 public:
  explicit FakeStream(std::shared_ptr<Script> i_script)
      : m_script(std::move(i_script)) {}

  std::expected<base::ReadResult, base::Error> read(
      const std::span<std::byte> o_buffer,
      const std::chrono::milliseconds i_timeout) override {
    return m_script->read(o_buffer, i_timeout);
  }

  std::expected<void, base::Error> write(
      const std::span<const std::byte> i_bytes) override {
    m_script->write(i_bytes);
    return {};
  }

  void cancel() override { m_script->close(); }

 private:
  std::shared_ptr<Script> m_script;
};

// A server that is not running until it is started. Each connection takes the
// next script.
class FakeServer final : public adb::Transport, public ports::ServerLauncher {
 public:
  explicit FakeServer(const bool i_running) : m_running(i_running) {}

  void accept(std::shared_ptr<Script> i_script) {
    const std::lock_guard lock(m_mutex);
    m_scripts.push_back(std::move(i_script));
  }

  // Starting the server fails from now on.
  void breakStarting() {
    const std::lock_guard lock(m_mutex);
    m_startable = false;
  }

  uint32_t startCount() {
    const std::lock_guard lock(m_mutex);
    return m_startCount;
  }

  std::expected<std::unique_ptr<adb::Stream>, base::Error> open() override {
    const std::lock_guard lock(m_mutex);
    if (!m_running || m_scripts.empty()) {
      return std::unexpected(
          base::Error{base::ERROR_CODE_IO, "connection refused"});
    }
    auto stream = std::make_unique<FakeStream>(std::move(m_scripts.front()));
    m_scripts.pop_front();
    return stream;
  }

  std::optional<ports::Process> startCommand() const override {
    return ports::Process{"adb", {"start-server"}};
  }

  std::expected<void, base::Error> startServer() override {
    const std::lock_guard lock(m_mutex);
    ++m_startCount;
    if (!m_startable) {
      return std::unexpected(
          base::Error{base::ERROR_CODE_IO, "adb was not found"});
    }
    m_running = true;
    return {};
  }

 private:
  std::mutex m_mutex;
  std::deque<std::shared_ptr<Script>> m_scripts;
  bool m_running;
  bool m_startable = true;
  uint32_t m_startCount = 0U;
};

class Recorder final : public ports::DeviceListener {
 public:
  void devicesChanged(const ports::DeviceSnapshot& i_snapshot) override {
    snapshots.push_back(i_snapshot);
  }
  std::vector<ports::DeviceSnapshot> snapshots;
};

// Runs each task at once, on the thread that posts it.
class InlineExecutor final : public ports::Executor {
 public:
  void post(std::unique_ptr<ports::Task> i_task) override { i_task->run(); }
};

// The device loop, which the test runs by hand, and the service on it.
class Rig {
 public:
  explicit Rig(FakeServer& o_server)
      : router(looper, reactor, io::Executors{cpu, file}),
        service(router, o_server, o_server, TIMES) {}

  // Handles all that waits.
  void run() {
    while (looper.loopOnce(router)) {
    }
  }

  // The channel that the watch opened last.
  ports::ChannelKey channel() const {
    REQUIRE_FALSE(reactor.opened.empty());
    return reactor.opened.back();
  }

  void emit(ports::IoEvent i_event) {
    reactor.emit(std::move(i_event));
    run();
  }

  void received(const std::string& i_text) {
    emit(ports::Received{channel(), io::FakeReactor::bytes(i_text)});
  }

  base::Looper<io::Envelope> looper;
  io::FakeReactor reactor;
  InlineExecutor cpu;
  InlineExecutor file;
  io::Router router;
  AdbDeviceService service;
};

// All a source gives until it ends.
std::string drain(ports::LiveSource& o_source) {
  std::string text;
  std::vector<std::byte> buffer(64U);
  while (true) {
    const auto result = o_source.read(buffer, std::chrono::milliseconds(2000));
    REQUIRE(result.has_value());
    REQUIRE(result->state != base::READ_STATE_TIMEOUT);
    if (result->state == base::READ_STATE_END) {
      return text;
    }
    for (const std::byte byte : std::span(buffer).first(result->size)) {
      text.push_back(static_cast<char>(byte));
    }
  }
}

TEST_CASE("AdbDeviceService opens the log of a device") {
  FakeServer server(true);
  // The first bytes of the log come with the last reply.
  const auto script = std::make_shared<Script>(
      std::vector<std::string>{"OK", "AY", "OKAYfirst\n", "second\n"});
  script->close();
  server.accept(script);
  Rig rig(server);
  AdbDeviceService& service = rig.service;

  auto source = service.openLogcat("abc");

  REQUIRE(source.has_value());
  CHECK(drain(**source) == "first\nsecond\n");
  CHECK(script->written() ==
        "0012host:transport:abc001eexec:logcat -v threadtime -T 1");
  CHECK(server.startCount() == 0U);
}

TEST_CASE("AdbDeviceService starts a server that cannot be reached") {
  FakeServer server(false);
  const auto script =
      std::make_shared<Script>(std::vector<std::string>{"OKAY", "OKAY"});
  script->close();
  server.accept(script);
  Rig rig(server);
  AdbDeviceService& service = rig.service;

  const auto source = service.openLogcat("abc");

  CHECK(source.has_value());
  CHECK(server.startCount() == 1U);
}

TEST_CASE("AdbDeviceService says why the server cannot be started") {
  FakeServer server(false);
  server.breakStarting();
  Rig rig(server);
  AdbDeviceService& service = rig.service;

  const auto source = service.openLogcat("abc");

  REQUIRE_FALSE(source.has_value());
  CHECK(source.error().message == "adb was not found");
}

TEST_CASE("AdbDeviceService does not start a server that refuses") {
  FakeServer server(true);
  server.accept(std::make_shared<Script>(
      std::vector<std::string>{"FAIL0016device 'abc' not found"}));
  Rig rig(server);
  AdbDeviceService& service = rig.service;

  const auto source = service.openLogcat("abc");

  REQUIRE_FALSE(source.has_value());
  CHECK(source.error().message == "device 'abc' not found");
  CHECK(server.startCount() == 0U);
}

TEST_CASE("AdbDeviceService gives up on a server that says nothing") {
  FakeServer server(true);
  server.accept(std::make_shared<Script>(std::vector<std::string>{}));
  base::Looper<io::Envelope> looper;
  io::FakeReactor reactor;
  InlineExecutor worker;
  io::Router router(looper, reactor, io::Executors{worker, worker});
  AdbDeviceService service(router, server, server,
                           AdbTimes{TIMES.firstPause, TIMES.longestPause,
                                    std::chrono::milliseconds(20)});

  const auto source = service.openLogcat("abc");

  REQUIRE_FALSE(source.has_value());
  CHECK(source.error().message == "the adb server did not answer");
}

TEST_CASE("AdbDeviceService tells of the devices as they change") {
  FakeServer server(false);
  Rig rig(server);
  Recorder recorder;

  rig.service.watch(recorder);
  rig.run();
  REQUIRE(rig.reactor.opened.size() == 1U);
  // Not reached: a process starts the server, and the watch tries again.
  rig.emit(ports::Closed{rig.channel(),
                         base::Error{base::ERROR_CODE_IO, "connection refused"},
                         std::nullopt});
  REQUIRE(rig.reactor.opened.size() == 2U);
  const ports::ChannelKey start = rig.channel();
  CHECK(start.local == DeviceWatchUpdate::START_CHANNEL);
  const auto* const process =
      std::get_if<ports::Process>(&rig.reactor.endpoints.back());
  REQUIRE(process != nullptr);
  CHECK(process->words == std::vector<std::string>{"start-server"});
  rig.emit(ports::Closed{start, std::nullopt, 0});
  REQUIRE(rig.reactor.opened.size() == 3U);
  rig.emit(ports::Opened{rig.channel()});
  REQUIRE_FALSE(rig.reactor.sent.empty());
  CHECK(io::FakeReactor::text(rig.reactor.sent.back().second) ==
        "0012host:track-devices");
  CHECK(recorder.snapshots.empty());

  rig.received("OKAY0009a\tdevice\n");

  REQUIRE(recorder.snapshots.size() == 1U);
  REQUIRE(recorder.snapshots[0].devices.size() == 1U);
  CHECK(recorder.snapshots[0].devices[0].serial == "a");
  CHECK_FALSE(recorder.snapshots[0].error.has_value());

  // A listener that comes later is told what is known.
  Recorder later;
  rig.service.watch(later);
  REQUIRE(later.snapshots.size() == 1U);
  CHECK(later.snapshots[0].devices.size() == 1U);
  rig.service.unwatch(later);

  rig.received("0000");
  CHECK(recorder.snapshots.size() == 2U);
  CHECK(later.snapshots.size() == 1U);
  rig.service.unwatch(recorder);
}

TEST_CASE("AdbDeviceService tries again at once when asked") {
  FakeServer server(true);
  Rig rig(server);
  Recorder recorder;
  rig.service.watch(recorder);
  rig.run();
  // The server runs: a lost connection starts nothing.
  rig.emit(ports::Opened{rig.channel()});
  rig.emit(ports::Closed{rig.channel(), std::nullopt, std::nullopt});
  REQUIRE(recorder.snapshots.size() == 1U);
  CHECK(recorder.snapshots[0].error.has_value());
  CHECK(rig.reactor.opened.size() == 1U);

  rig.service.retry();
  rig.run();

  CHECK(rig.reactor.opened.size() == 2U);
  CHECK(server.startCount() == 0U);
  rig.service.unwatch(recorder);
}

}  // namespace
}  // namespace iv::device
