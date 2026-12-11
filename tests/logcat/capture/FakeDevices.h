#pragma once

// A device service of the test's own, and a store in memory, for tests of
// streaming.

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "MemoryTempFileStore.h"
#include "iv/ports/DeviceService.h"
#include "iv/ports/TempFileStore.h"

namespace iv::logcat {

// What one opened log gives. The test adds to it while it is read.
class FakeLog {
 public:
  void send(std::string i_bytes) {
    {
      const std::lock_guard lock(m_mutex);
      m_pieces.push_back(std::move(i_bytes));
    }
    m_changed.notify_all();
  }

  // After what was sent, the log ends by itself.
  void end() {
    {
      const std::lock_guard lock(m_mutex);
      m_ended = true;
    }
    m_changed.notify_all();
  }

  void cancel() {
    {
      const std::lock_guard lock(m_mutex);
      m_cancelled = true;
    }
    m_changed.notify_all();
  }

  bool isCancelled() {
    const std::lock_guard lock(m_mutex);
    return m_cancelled;
  }

  // Whether all that was sent has been read.
  bool isRead() {
    const std::lock_guard lock(m_mutex);
    return m_pieces.empty();
  }

  base::ReadResult read(const std::span<std::byte> o_buffer,
                        const std::chrono::milliseconds i_timeout) {
    std::unique_lock lock(m_mutex);
    m_changed.wait_for(lock, i_timeout, [this] {
      return m_cancelled || m_ended || !m_pieces.empty();
    });
    if (m_cancelled) {
      return {base::READ_STATE_END, 0U};
    }
    if (m_pieces.empty()) {
      return {m_ended ? base::READ_STATE_END : base::READ_STATE_TIMEOUT, 0U};
    }
    std::string& piece = m_pieces.front();
    const size_t count = std::min(o_buffer.size(), piece.size());
    std::ranges::copy(std::as_bytes(std::span(piece)).first(count),
                      o_buffer.begin());
    piece.erase(0U, count);
    if (piece.empty()) {
      m_pieces.pop_front();
    }
    return {base::READ_STATE_DATA, count};
  }

 private:
  std::mutex m_mutex;
  std::condition_variable m_changed;
  std::deque<std::string> m_pieces;
  bool m_ended = false;
  bool m_cancelled = false;
};

class FakeSource final : public ports::LiveSource {
 public:
  explicit FakeSource(std::shared_ptr<FakeLog> i_log)
      : m_log(std::move(i_log)) {}

  std::expected<base::ReadResult, base::Error> read(
      const std::span<std::byte> o_buffer,
      const std::chrono::milliseconds i_timeout) override {
    return m_log->read(o_buffer, i_timeout);
  }

  void cancel() override { m_log->cancel(); }

 private:
  std::shared_ptr<FakeLog> m_log;
};

class FakeDeviceService final : public ports::DeviceService {
 public:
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

  std::expected<std::unique_ptr<ports::LiveSource>, base::Error> openLogcat(
      const std::string& i_serial) override {
    std::unique_lock lock(m_mutex);
    m_opened.push_back(i_serial);
    m_changed.notify_all();
    m_changed.wait(lock, [this] { return !m_held; });
    if (m_logs.empty()) {
      return std::unexpected(
          base::Error{base::ERROR_CODE_NOT_FOUND, "no such device"});
    }
    auto source = std::make_unique<FakeSource>(std::move(m_logs.front()));
    m_logs.pop_front();
    return source;
  }

  // The log that the next openLogcat opens.
  std::shared_ptr<FakeLog> addLog() {
    const std::lock_guard lock(m_mutex);
    m_logs.push_back(std::make_shared<FakeLog>());
    return m_logs.back();
  }

  // Opening takes until release.
  void hold() {
    const std::lock_guard lock(m_mutex);
    m_held = true;
  }

  void release() {
    {
      const std::lock_guard lock(m_mutex);
      m_held = false;
    }
    m_changed.notify_all();
  }

  void waitUntilOpening() {
    std::unique_lock lock(m_mutex);
    m_changed.wait(lock, [this] { return !m_opened.empty(); });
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
  std::mutex m_mutex;
  std::condition_variable m_changed;
  std::deque<std::shared_ptr<FakeLog>> m_logs;
  std::vector<std::string> m_opened;
  ports::DeviceListener* m_listener = nullptr;
  uint32_t m_retryCount = 0U;
  bool m_held = false;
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
