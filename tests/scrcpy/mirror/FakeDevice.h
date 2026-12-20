#pragma once

// A fake device for the tests of the mirror service: channels that the test
// feeds and reads, a link that hands them out, and a sink that keeps what it
// is given. They run on the service's threads, where Catch cannot check
// anything, so they only record.

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "iv/ports/DeviceLink.h"
#include "iv/ports/VideoSink.h"

namespace iv::scrcpy {

// A channel with bytes that the test makes arrive, and bytes that it reads.
class FakeChannel final : public ports::DeviceChannel {
 public:
  void feed(const std::string& i_bytes) {
    {
      const std::lock_guard lock(m_mutex);
      m_incoming.insert(m_incoming.end(), i_bytes.begin(), i_bytes.end());
    }
    m_changed.notify_all();
  }

  // The other side hangs up: what was fed is read, and then the end.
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

  bool isCancelled() {
    const std::lock_guard lock(m_mutex);
    return m_cancelled;
  }

  std::expected<base::ReadResult, base::Error> read(
      const std::span<std::byte> o_buffer,
      const std::chrono::milliseconds i_timeout) override {
    std::unique_lock lock(m_mutex);
    m_changed.wait_for(lock, i_timeout, [this] {
      return m_cancelled || m_closed || !m_incoming.empty();
    });
    if (m_cancelled) {
      return base::ReadResult{base::READ_STATE_END, 0U};
    }
    if (!m_incoming.empty()) {
      const size_t count = std::min(o_buffer.size(), m_incoming.size());
      for (size_t index = 0U; index < count; ++index) {
        o_buffer[index] = static_cast<std::byte>(m_incoming.front());
        m_incoming.pop_front();
      }
      return base::ReadResult{base::READ_STATE_DATA, count};
    }
    return base::ReadResult{
        m_closed ? base::READ_STATE_END : base::READ_STATE_TIMEOUT, 0U};
  }

  std::expected<void, base::Error> write(
      const std::span<const std::byte> i_bytes,
      const std::chrono::milliseconds /*i_timeout*/) override {
    const std::lock_guard lock(m_mutex);
    if (m_cancelled) {
      return std::unexpected(
          base::Error{base::ERROR_CODE_IO, "the channel was cancelled"});
    }
    for (const std::byte byte : i_bytes) {
      m_written.push_back(static_cast<char>(byte));
    }
    return {};
  }

  void cancel() override {
    {
      const std::lock_guard lock(m_mutex);
      m_cancelled = true;
    }
    m_changed.notify_all();
  }

 private:
  std::mutex m_mutex;
  std::condition_variable m_changed;
  std::deque<char> m_incoming;
  std::string m_written;
  bool m_closed = false;
  bool m_cancelled = false;
};

// What the service gets from a link: a handle on a channel that the test also
// holds.
class FakeHandle final : public ports::DeviceChannel {
 public:
  explicit FakeHandle(std::shared_ptr<FakeChannel> i_channel)
      : m_channel(std::move(i_channel)) {}

  std::expected<base::ReadResult, base::Error> read(
      const std::span<std::byte> o_buffer,
      const std::chrono::milliseconds i_timeout) override {
    return m_channel->read(o_buffer, i_timeout);
  }
  std::expected<void, base::Error> write(
      const std::span<const std::byte> i_bytes,
      const std::chrono::milliseconds i_timeout) override {
    return m_channel->write(i_bytes, i_timeout);
  }
  void cancel() override { m_channel->cancel(); }

 private:
  std::shared_ptr<FakeChannel> m_channel;
};

class FakeLink final : public ports::DeviceLink {
 public:
  // What the test can set before, and look at after.
  std::optional<base::Error> pushError;
  // A push waits until this is true, if it is set.
  bool holdPush = false;
  // This many connects are refused before the first one that is not.
  uint32_t refusals = 0U;
  // Every connect is refused.
  bool refuseAll = false;

  void releasePush() {
    {
      const std::lock_guard lock(m_mutex);
      holdPush = false;
    }
    m_changed.notify_all();
  }

  std::expected<void, base::Error> push(
      const std::string& i_serial, const std::span<const std::byte> i_bytes,
      const std::string& i_remotePath) override {
    std::unique_lock lock(m_mutex);
    m_pushes.push_back(i_serial + " " + std::to_string(i_bytes.size()) + " " +
                       i_remotePath);
    m_changed.wait(lock, [this] { return !holdPush; });
    if (pushError) {
      return std::unexpected(*pushError);
    }
    return {};
  }

  std::expected<std::unique_ptr<ports::LiveSource>, base::Error> run(
      const std::string& /*i_serial*/, const std::string& i_command) override {
    const std::lock_guard lock(m_mutex);
    m_commands.push_back(i_command);
    const auto shell = std::make_shared<FakeChannel>();
    m_shells.push_back(shell);
    m_changed.notify_all();
    return std::make_unique<FakeHandle>(shell);
  }

  std::expected<std::unique_ptr<ports::DeviceChannel>, base::Error> connect(
      const std::string& /*i_serial*/, const std::string& i_socket) override {
    const std::lock_guard lock(m_mutex);
    m_sockets.push_back(i_socket);
    ++m_connects;
    m_changed.notify_all();
    if (refuseAll || m_connects <= refusals) {
      return std::unexpected(
          base::Error{base::ERROR_CODE_IO, "connection refused"});
    }
    const auto channel = std::make_shared<FakeChannel>();
    m_channels.push_back(channel);
    m_changed.notify_all();
    return std::make_unique<FakeHandle>(channel);
  }

  std::vector<std::string> pushes() {
    const std::lock_guard lock(m_mutex);
    return m_pushes;
  }
  std::vector<std::string> commands() {
    const std::lock_guard lock(m_mutex);
    return m_commands;
  }
  std::vector<std::string> sockets() {
    const std::lock_guard lock(m_mutex);
    return m_sockets;
  }
  uint32_t connects() {
    const std::lock_guard lock(m_mutex);
    return m_connects;
  }

  // The n-th shell, channel, once there is one: waits.
  std::shared_ptr<FakeChannel> shell(const size_t i_index) {
    return waitForItem(m_shells, i_index);
  }
  // Channels come in pairs for each mirror: video, then control.
  std::shared_ptr<FakeChannel> channel(const size_t i_index) {
    return waitForItem(m_channels, i_index);
  }

 private:
  std::shared_ptr<FakeChannel> waitForItem(
      const std::vector<std::shared_ptr<FakeChannel>>& i_items,
      const size_t i_index) {
    std::unique_lock lock(m_mutex);
    m_changed.wait_for(lock, std::chrono::seconds(10),
                       [&] { return i_items.size() > i_index; });
    return i_items.size() > i_index ? i_items[i_index] : nullptr;
  }

  std::mutex m_mutex;
  std::condition_variable m_changed;
  std::vector<std::string> m_pushes;
  std::vector<std::string> m_commands;
  std::vector<std::string> m_sockets;
  std::vector<std::shared_ptr<FakeChannel>> m_shells;
  std::vector<std::shared_ptr<FakeChannel>> m_channels;
  uint32_t m_connects = 0U;
};

class FakeSink final : public ports::VideoSink {
 public:
  std::optional<base::Error> failure;  // pushes fail with this, if set

  std::expected<void, base::Error> push(ports::VideoPacket i_packet) override {
    const std::lock_guard lock(m_mutex);
    if (failure) {
      return std::unexpected(*failure);
    }
    m_packets.push_back(std::move(i_packet));
    return {};
  }

  void reset() override {
    const std::lock_guard lock(m_mutex);
    ++m_resets;
  }

  std::vector<ports::VideoPacket> packets() {
    const std::lock_guard lock(m_mutex);
    return m_packets;
  }
  uint32_t resets() {
    const std::lock_guard lock(m_mutex);
    return m_resets;
  }

 private:
  std::mutex m_mutex;
  std::vector<ports::VideoPacket> m_packets;
  uint32_t m_resets = 0U;
};

}  // namespace iv::scrcpy
