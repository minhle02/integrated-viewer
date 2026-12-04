#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "iv/device/AdbDeviceService.h"

namespace iv::device {
namespace {

// Long enough that a test waiting this long has failed.
constexpr std::chrono::seconds PATIENCE{10};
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
    {
      const std::lock_guard lock(m_mutex);
      m_snapshots.push_back(i_snapshot);
    }
    m_changed.notify_all();
  }

  // The snapshot at i_index, once it has come.
  ports::DeviceSnapshot at(const size_t i_index) {
    std::unique_lock lock(m_mutex);
    REQUIRE(m_changed.wait_for(lock, PATIENCE, [this, i_index] {
      return m_snapshots.size() > i_index;
    }));
    return m_snapshots[i_index];
  }

  // Whether a snapshot says i_message.
  bool waitForError(const std::string& i_message) {
    std::unique_lock lock(m_mutex);
    return m_changed.wait_for(lock, PATIENCE, [this, &i_message] {
      return std::ranges::any_of(
          m_snapshots, [&i_message](const ports::DeviceSnapshot& i_one) {
            return i_one.error && i_one.error->message == i_message;
          });
    });
  }

 private:
  std::mutex m_mutex;
  std::condition_variable m_changed;
  std::vector<ports::DeviceSnapshot> m_snapshots;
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
  AdbDeviceService service(server, server, TIMES);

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
  AdbDeviceService service(server, server, TIMES);

  const auto source = service.openLogcat("abc");

  CHECK(source.has_value());
  CHECK(server.startCount() == 1U);
}

TEST_CASE("AdbDeviceService says why the server cannot be started") {
  FakeServer server(false);
  server.breakStarting();
  AdbDeviceService service(server, server, TIMES);

  const auto source = service.openLogcat("abc");

  REQUIRE_FALSE(source.has_value());
  CHECK(source.error().message == "adb was not found");
}

TEST_CASE("AdbDeviceService does not start a server that refuses") {
  FakeServer server(true);
  server.accept(std::make_shared<Script>(
      std::vector<std::string>{"FAIL0016device 'abc' not found"}));
  AdbDeviceService service(server, server, TIMES);

  const auto source = service.openLogcat("abc");

  REQUIRE_FALSE(source.has_value());
  CHECK(source.error().message == "device 'abc' not found");
  CHECK(server.startCount() == 0U);
}

TEST_CASE("AdbDeviceService gives up on a server that says nothing") {
  FakeServer server(true);
  server.accept(std::make_shared<Script>(std::vector<std::string>{}));
  AdbDeviceService service(server, server,
                           AdbTimes{TIMES.firstPause, TIMES.longestPause,
                                    std::chrono::milliseconds(20)});

  const auto source = service.openLogcat("abc");

  REQUIRE_FALSE(source.has_value());
  CHECK(source.error().message == "the adb server did not answer");
}

TEST_CASE("AdbDeviceService tells of the devices as they change") {
  FakeServer server(false);
  const auto script = std::make_shared<Script>(std::vector<std::string>{
      "OKAY0000", "0022a\tdevice\nb\toffline\nc\tunauthorized\n"});
  server.accept(script);
  Recorder recorder;
  AdbDeviceService service(server, server, TIMES);

  service.watch(recorder);

  CHECK(recorder.at(0U).devices.empty());
  const ports::DeviceSnapshot three = recorder.at(1U);
  REQUIRE(three.devices.size() == 3U);
  CHECK(three.devices[0].serial == "a");
  CHECK(three.devices[0].status == ports::DEVICE_STATUS_READY);
  CHECK(three.devices[1].status == ports::DEVICE_STATUS_OFFLINE);
  CHECK(three.devices[2].status == ports::DEVICE_STATUS_UNAUTHORIZED);
  CHECK_FALSE(three.error.has_value());
  CHECK(server.startCount() == 1U);

  // A listener that comes later is told what is known.
  Recorder later;
  service.watch(later);
  CHECK(later.at(0U).devices.size() == 3U);
  service.unwatch(later);
  service.unwatch(recorder);
}

TEST_CASE("AdbDeviceService starts the server again only when asked") {
  FakeServer server(false);
  server.breakStarting();
  Recorder recorder;
  AdbDeviceService service(server, server, TIMES);

  service.watch(recorder);
  CHECK(recorder.waitForError("adb was not found"));
  // It goes on trying to connect, without starting anything.
  CHECK(recorder.waitForError("connection refused"));
  CHECK(server.startCount() == 1U);

  service.retry();
  // The retry's start also fails.
  const auto deadline = std::chrono::steady_clock::now() + PATIENCE;
  while (server.startCount() < 2U &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::yield();
  }
  CHECK(server.startCount() == 2U);
  service.unwatch(recorder);
}

TEST_CASE("AdbDeviceService reports a lost server and comes back") {
  FakeServer server(true);
  const auto first =
      std::make_shared<Script>(std::vector<std::string>{"OKAY0009a\tdevice\n"});
  first->close();
  server.accept(first);
  const auto second =
      std::make_shared<Script>(std::vector<std::string>{"OKAY0009b\tdevice\n"});
  server.accept(second);
  Recorder recorder;
  AdbDeviceService service(server, server, TIMES);

  service.watch(recorder);

  CHECK(recorder.at(0U).devices.at(0U).serial == "a");
  CHECK(recorder.at(1U).devices.empty());
  CHECK(recorder.at(1U).error.has_value());
  CHECK(recorder.at(2U).devices.at(0U).serial == "b");
  service.unwatch(recorder);
}

}  // namespace
}  // namespace iv::device
