#pragma once

// A device service of the test's own, which is also the adb server of its
// device loop, and a store in memory, for tests of streaming.

#include <algorithm>
#include <charconv>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <format>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../../io/BorrowedReactor.h"
#include "MemoryTempFileStore.h"
#include "iv/base/Clock.h"
#include "iv/io/DeviceLoop.h"
#include "iv/io/ThreadLoop.h"
#include "iv/platform/ThreadPool.h"
#include "iv/ports/DeviceService.h"
#include "iv/ports/Reactor.h"
#include "iv/ports/TempFileStore.h"

namespace iv::logcat {

// What one opened log gives. The test adds to it while it is read.
class FakeLog {
 public:
  void send(std::string i_bytes) {
    std::function<void()> wake;
    {
      const std::lock_guard lock(m_mutex);
      m_pieces.push_back(std::move(i_bytes));
      wake = m_wake;
    }
    if (wake) {
      wake();
    }
  }

  // After what was sent, the log ends by itself.
  void end() {
    std::function<void()> wake;
    {
      const std::lock_guard lock(m_mutex);
      m_ended = true;
      wake = m_wake;
    }
    if (wake) {
      wake();
    }
  }

  bool isCancelled() {
    const std::lock_guard lock(m_mutex);
    return m_cancelled;
  }

  // Whether all that was sent has been given to the loop.
  bool isRead() {
    const std::lock_guard lock(m_mutex);
    return m_pieces.empty() && m_given == 0U;
  }

  // The side of the fake adb server, which calls them with its own lock held.

  // i_wake is called when there is more to take.
  void attach(std::function<void()> i_wake) {
    const std::lock_guard lock(m_mutex);
    m_wake = std::move(i_wake);
  }

  // The channel of the log closed.
  void cancel() {
    const std::lock_guard lock(m_mutex);
    m_cancelled = true;
    m_wake = nullptr;
  }

  // What was sent and is not taken yet. Each that is not empty is given to
  // the loop later.
  std::string take() {
    const std::lock_guard lock(m_mutex);
    std::string bytes;
    for (const std::string& piece : m_pieces) {
      bytes += piece;
    }
    m_pieces.clear();
    if (!bytes.empty()) {
      ++m_given;
    }
    return bytes;
  }

  void given() {
    const std::lock_guard lock(m_mutex);
    --m_given;
  }

  // Whether the log ended, and all of it was taken.
  bool isOver() {
    const std::lock_guard lock(m_mutex);
    return m_ended && m_pieces.empty();
  }

 private:
  std::mutex m_mutex;
  std::deque<std::string> m_pieces;
  std::function<void()> m_wake;
  uint32_t m_given = 0U;  // taken, and not given to the loop yet
  bool m_ended = false;
  bool m_cancelled = false;
};

// The devices of a test, and its adb server: a reactor whose channels answer
// as the adb server does. "host:transport:..." is always OKAY. A logcat opens
// the next log of addLog, or fails with "no such device" if there is none.
class FakeDeviceService final : public ports::DeviceService,
                                public ports::Reactor {
 public:
  FakeDeviceService() = default;
  FakeDeviceService(const FakeDeviceService&) = delete;
  FakeDeviceService& operator=(const FakeDeviceService&) = delete;
  FakeDeviceService(FakeDeviceService&&) = delete;
  FakeDeviceService& operator=(FakeDeviceService&&) = delete;

  ~FakeDeviceService() override { hangUp(); }

  // DeviceService.

  void watch(ports::DeviceListener& i_listener) override {
    const std::lock_guard lock(m_mutex);
    m_listener = &i_listener;
  }

  void unwatch(ports::DeviceListener& /*i_listener*/) override {
    const std::lock_guard lock(m_mutex);
    m_listener = nullptr;
  }

  void retry() override {
    const std::lock_guard lock(m_mutex);
    ++m_retryCount;
  }

  // The logs are opened through the loop.
  std::expected<std::unique_ptr<ports::LiveSource>, base::Error> openLogcat(
      const std::string& /*i_serial*/) override {
    return std::unexpected(
        base::Error{base::ERROR_CODE_NOT_FOUND, "use the device loop"});
  }

  // Reactor, on the loop's thread but for wake.

  void wait(const std::optional<base::Clock::time_point> i_deadline) override {
    std::unique_lock lock(m_mutex);
    const auto ready = [this] { return m_woken || !m_events.empty(); };
    if (i_deadline) {
      m_changed.wait_until(lock, *i_deadline, ready);
    } else {
      m_changed.wait(lock, ready);
    }
    m_woken = false;
    collect();
    while (!m_events.empty()) {
      Event event = std::move(m_events.front());
      m_events.pop_front();
      lock.unlock();
      m_sink->deliver(std::move(event.event));
      if (event.from) {
        event.from->given();
      }
      lock.lock();
    }
  }

  void wake() override {
    {
      const std::lock_guard lock(m_mutex);
      m_woken = true;
    }
    m_changed.notify_all();
  }

  void setSink(ports::IoSink& i_sink) override {
    const std::lock_guard lock(m_mutex);
    m_sink = &i_sink;
  }

  void open(const ports::ChannelKey i_channel,
            const ports::Endpoint& /*i_to*/) override {
    {
      const std::lock_guard lock(m_mutex);
      Channel channel;
      channel.key = i_channel;
      m_channels.push_back(std::move(channel));
      ++m_openCount;
      if (!m_held) {
        openAll();
      }
    }
    m_changed.notify_all();
  }

  void send(const ports::ChannelKey i_channel,
            std::vector<std::byte> i_bytes) override {
    const std::lock_guard lock(m_mutex);
    Channel* const channel = find(i_channel);
    if (channel == nullptr) {
      return;
    }
    for (const std::byte byte : i_bytes) {
      channel->asked.push_back(static_cast<char>(byte));
    }
    answer(*channel);
    m_events.push_back({ports::Sent{i_channel}, nullptr});
  }

  void pauseRead(const ports::ChannelKey i_channel) override {
    const std::lock_guard lock(m_mutex);
    Channel* const channel = find(i_channel);
    if (channel != nullptr) {
      channel->paused = true;
    }
  }

  void resumeRead(const ports::ChannelKey i_channel) override {
    {
      const std::lock_guard lock(m_mutex);
      Channel* const channel = find(i_channel);
      if (channel != nullptr) {
        channel->paused = false;
      }
      m_woken = true;
    }
    m_changed.notify_all();
  }

  void close(const ports::ChannelKey i_channel) override {
    const std::lock_guard lock(m_mutex);
    const auto same = [i_channel](const ports::ChannelKey i_one) {
      return i_one.owner == i_channel.owner && i_one.local == i_channel.local;
    };
    std::erase_if(m_events, [&](const Event& i_event) {
      const bool drop = same(keyOf(i_event.event));
      if (drop && i_event.from) {
        i_event.from->given();
      }
      return drop;
    });
    std::erase_if(m_channels, [&](const Channel& i_one) {
      if (!same(i_one.key)) {
        return false;
      }
      if (i_one.log) {
        i_one.log->cancel();
      }
      return true;
    });
  }

  // The test's side.

  // The log that the next logcat opens.
  std::shared_ptr<FakeLog> addLog() {
    const std::lock_guard lock(m_mutex);
    m_logs.push_back(std::make_shared<FakeLog>());
    return m_logs.back();
  }

  // Channels do not open until release.
  void hold() {
    const std::lock_guard lock(m_mutex);
    m_held = true;
  }

  void release() {
    {
      const std::lock_guard lock(m_mutex);
      m_held = false;
      openAll();
    }
    m_changed.notify_all();
  }

  // Ends all channels, as a reactor that ends closes its sockets. Call it
  // when the loop has stopped.
  void hangUp() {
    const std::lock_guard lock(m_mutex);
    for (const Channel& channel : m_channels) {
      if (channel.log) {
        channel.log->cancel();
      }
    }
    m_channels.clear();
    for (const Event& event : m_events) {
      if (event.from) {
        event.from->given();
      }
    }
    m_events.clear();
  }

  void waitUntilOpening() {
    std::unique_lock lock(m_mutex);
    m_changed.wait(lock, [this] { return m_openCount > 0U; });
  }

  void tell(const ports::DeviceSnapshot& i_snapshot) {
    const std::lock_guard lock(m_mutex);
    if (m_listener != nullptr) {
      m_listener->devicesChanged(i_snapshot);
    }
  }

  bool isWatched() {
    const std::lock_guard lock(m_mutex);
    return m_listener != nullptr;
  }

  uint32_t retryCount() {
    const std::lock_guard lock(m_mutex);
    return m_retryCount;
  }

 private:
  struct Channel {
    ports::ChannelKey key;
    std::string asked;  // requests not answered yet
    std::shared_ptr<FakeLog> log;
    bool opened = false;
    bool paused = false;
    bool over = false;
  };

  struct Event {
    ports::IoEvent event;
    std::shared_ptr<FakeLog> from;  // whose bytes it gives
  };

  static ports::ChannelKey keyOf(const ports::IoEvent& i_event) {
    return std::visit([](const auto& i_one) { return i_one.channel; }, i_event);
  }

  static std::vector<std::byte> bytesOf(const std::string_view i_text) {
    std::vector<std::byte> bytes;
    for (const char letter : i_text) {
      bytes.push_back(static_cast<std::byte>(letter));
    }
    return bytes;
  }

  Channel* find(const ports::ChannelKey i_channel) {
    const auto found =
        std::ranges::find_if(m_channels, [i_channel](const Channel& i_one) {
          return i_one.key.owner == i_channel.owner &&
                 i_one.key.local == i_channel.local;
        });
    return found == m_channels.end() ? nullptr : &*found;
  }

  // The lock is held.
  void openAll() {
    for (Channel& channel : m_channels) {
      if (!channel.opened) {
        channel.opened = true;
        m_events.push_back({ports::Opened{channel.key}, nullptr});
      }
    }
  }

  // Answers each whole request: four hex digits of length, then the request.
  // The lock is held.
  void answer(Channel& o_channel) {
    while (o_channel.asked.size() >= 4U) {
      uint32_t length = 0U;
      const char* const digits = o_channel.asked.data();
      std::from_chars(digits, digits + 4, length, 16);
      if (o_channel.asked.size() < 4U + length) {
        return;
      }
      const std::string request = o_channel.asked.substr(4U, length);
      o_channel.asked.erase(0U, 4U + length);
      if (request.starts_with("host:transport:")) {
        reply(o_channel, "OKAY");
      } else if (request.starts_with("exec:logcat") && !m_logs.empty()) {
        reply(o_channel, "OKAY");
        o_channel.log = std::move(m_logs.front());
        m_logs.pop_front();
        o_channel.log->attach([this] { wake(); });
      } else {
        const std::string_view why = request.starts_with("exec:logcat")
                                         ? "no such device"
                                         : "unknown service";
        reply(o_channel, std::format("FAIL{:04x}{}", why.size(), why));
        m_events.push_back(
            {ports::Closed{o_channel.key, std::nullopt, std::nullopt},
             nullptr});
        o_channel.over = true;
      }
    }
  }

  void reply(const Channel& i_channel, const std::string_view i_text) {
    m_events.push_back(
        {ports::Received{i_channel.key, bytesOf(i_text)}, nullptr});
  }

  // Takes what the open logs gave. The lock is held.
  void collect() {
    for (Channel& channel : m_channels) {
      if (!channel.log || channel.paused || channel.over) {
        continue;
      }
      const std::string bytes = channel.log->take();
      if (!bytes.empty()) {
        m_events.push_back(
            {ports::Received{channel.key, bytesOf(bytes)}, channel.log});
      }
      if (channel.log->isOver()) {
        channel.over = true;
        m_events.push_back(
            {ports::Closed{channel.key, std::nullopt, std::nullopt}, nullptr});
      }
    }
  }

  std::mutex m_mutex;
  std::condition_variable m_changed;
  ports::IoSink* m_sink = nullptr;
  std::deque<std::shared_ptr<FakeLog>> m_logs;
  std::vector<Channel> m_channels;
  std::deque<Event> m_events;
  ports::DeviceListener* m_listener = nullptr;
  uint32_t m_openCount = 0U;
  uint32_t m_retryCount = 0U;
  bool m_held = false;
  bool m_woken = false;
};

// The device loop of a test: a thread that runs the features, with the fake
// adb server of the devices as its reactor.
class TestDeviceLoop final : public io::DeviceLoop {
 public:
  // The devices must outlive this object.
  explicit TestDeviceLoop(FakeDeviceService& o_devices)
      : m_devices(o_devices),
        m_worker(1U),
        m_loop(std::make_unique<io::BorrowedReactor>(o_devices),
               io::Executors{m_worker, m_worker}) {}
  TestDeviceLoop(const TestDeviceLoop&) = delete;
  TestDeviceLoop& operator=(const TestDeviceLoop&) = delete;
  TestDeviceLoop(TestDeviceLoop&&) = delete;
  TestDeviceLoop& operator=(TestDeviceLoop&&) = delete;
  ~TestDeviceLoop() override { shutdown(); }

  io::Router& router() override { return m_loop.router(); }
  void start() override { m_loop.start(); }
  // Stops the loop, then the worker, and ends the channels, as the sockets of
  // a reactor end with its loop.
  void shutdown() override {
    m_loop.shutdown();
    m_worker.shutdown();
    m_devices.hangUp();
  }

 private:
  FakeDeviceService& m_devices;
  platform::ThreadPool m_worker;
  io::ThreadLoop m_loop;
};

// The files of a test that streams: the captures are read from their store,
// and all others from i_files.
class StreamingFiles final : public ports::FileSystem {
 public:
  // Both must outlive this object.
  StreamingFiles(ports::FileSystem& i_files, ports::TempFileStore& i_captures)
      : m_files(i_files), m_captures(i_captures) {}

  std::expected<std::unique_ptr<ports::ByteSource>, base::Error> open(
      const ports::FileRef& i_file) override {
    return of(i_file).open(i_file);
  }

  std::expected<std::string, base::Error> identity(
      const ports::FileRef& i_file) override {
    return of(i_file).identity(i_file);
  }

 private:
  ports::FileSystem& of(const ports::FileRef& i_file) {
    return i_file.volume == ports::VOLUME_ID_CAPTURES ? m_captures : m_files;
  }

  ports::FileSystem& m_files;
  ports::FileSystem& m_captures;
};

}  // namespace iv::logcat
