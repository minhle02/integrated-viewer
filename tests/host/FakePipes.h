#pragma once

#include <algorithm>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <mutex>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "iv/base/Error.h"
#include "iv/host/Frame.h"
#include "iv/ports/PipeIn.h"
#include "iv/ports/PipeOut.h"

namespace iv::host {

inline std::vector<std::byte> bytesOf(const std::string_view i_text) {
  const auto bytes = std::as_bytes(std::span(i_text));
  return {bytes.begin(), bytes.end()};
}

// A frame as the wire has it, written out here by hand, so that the tests do
// not trust the code they test.
inline std::vector<std::byte> frameBytes(
    const uint8_t i_kind, const std::vector<std::byte>& i_payload) {
  std::vector<std::byte> bytes;
  const auto length = static_cast<uint32_t>(i_payload.size());
  for (uint32_t shift = 0U; shift < 32U; shift += 8U) {
    bytes.push_back(static_cast<std::byte>((length >> shift) & 0xFFU));
  }
  bytes.push_back(static_cast<std::byte>(i_kind));
  bytes.insert(bytes.end(), i_payload.begin(), i_payload.end());
  return bytes;
}

// What a pipe gives: chunks in the order given, then the end of the pipe, or
// an error.
class ScriptedPipeIn final : public ports::PipeIn {
 public:
  explicit ScriptedPipeIn(std::vector<std::vector<std::byte>> i_chunks,
                          std::optional<base::Error> i_failAtEnd = {})
      : m_chunks(i_chunks.begin(), i_chunks.end()),
        m_failAtEnd(std::move(i_failAtEnd)) {}

  std::expected<size_t, base::Error> read(
      const std::span<std::byte> o_buffer) override {
    if (m_chunks.empty()) {
      if (m_failAtEnd) {
        return std::unexpected(*m_failAtEnd);
      }
      return size_t{0};
    }
    std::vector<std::byte>& chunk = m_chunks.front();
    const size_t take = std::min(chunk.size(), o_buffer.size());
    std::copy_n(chunk.begin(), take, o_buffer.begin());
    chunk.erase(chunk.begin(), chunk.begin() + static_cast<ptrdiff_t>(take));
    if (chunk.empty()) {
      m_chunks.pop_front();
    }
    return take;
  }

  void cancel() override {}  // a read here never waits

 private:
  std::deque<std::vector<std::byte>> m_chunks;
  std::optional<base::Error> m_failAtEnd;
};

// What a pipe gives as the test puts it in, while the reader waits: after
// close() or cancel() the reads give 0.
class QueuePipeIn final : public ports::PipeIn {
 public:
  void push(std::vector<std::byte> i_bytes) {
    {
      const std::scoped_lock lock(m_mutex);
      m_chunks.push_back(std::move(i_bytes));
    }
    m_changed.notify_all();
  }

  // The other side closes: the reads give what is queued, then 0.
  void close() {
    {
      const std::scoped_lock lock(m_mutex);
      m_closed = true;
    }
    m_changed.notify_all();
  }

  std::expected<size_t, base::Error> read(
      const std::span<std::byte> o_buffer) override {
    std::unique_lock lock(m_mutex);
    m_changed.wait(
        lock, [&] { return m_cancelled || m_closed || !m_chunks.empty(); });
    if (m_cancelled || m_chunks.empty()) {
      return size_t{0};
    }
    std::vector<std::byte>& chunk = m_chunks.front();
    const size_t take = std::min(chunk.size(), o_buffer.size());
    std::copy_n(chunk.begin(), take, o_buffer.begin());
    chunk.erase(chunk.begin(), chunk.begin() + static_cast<ptrdiff_t>(take));
    if (chunk.empty()) {
      m_chunks.pop_front();
    }
    return take;
  }

  void cancel() override {
    {
      const std::scoped_lock lock(m_mutex);
      m_cancelled = true;
    }
    m_changed.notify_all();
  }

 private:
  std::mutex m_mutex;
  std::condition_variable m_changed;
  std::deque<std::vector<std::byte>> m_chunks;
  bool m_closed = false;
  bool m_cancelled = false;
};

// What a pipe takes, kept. It can be made to wait, and to fail.
class MemoryPipeOut final : public ports::PipeOut {
 public:
  // The writes after this many fail. Not set: none does.
  void failAfter(const size_t i_writes) {
    const std::scoped_lock lock(m_mutex);
    m_failAfter = i_writes;
  }

  // Until open(), a write waits before it takes its bytes.
  void close() {
    const std::scoped_lock lock(m_mutex);
    m_open = false;
  }
  void open() {
    {
      const std::scoped_lock lock(m_mutex);
      m_open = true;
    }
    m_changed.notify_all();
  }

  // Waits until i_count writes have started: a write that waits has.
  void waitForWrites(const size_t i_count) {
    std::unique_lock lock(m_mutex);
    m_changed.wait(lock, [&] { return m_started >= i_count; });
  }

  // Waits until the pipe holds at least i_count bytes.
  void waitForBytes(const size_t i_count) {
    std::unique_lock lock(m_mutex);
    m_changed.wait(lock, [&] { return m_bytes.size() >= i_count; });
  }

  std::vector<std::byte> bytes() {
    const std::scoped_lock lock(m_mutex);
    return m_bytes;
  }

  std::expected<void, base::Error> write(
      const std::span<const std::byte> i_bytes) override {
    std::unique_lock lock(m_mutex);
    ++m_started;
    m_changed.notify_all();
    m_changed.wait(lock, [&] { return m_open; });
    if (m_failAfter && m_done >= *m_failAfter) {
      return std::unexpected(
          base::Error{base::ERROR_CODE_IO, "the pipe is closed"});
    }
    ++m_done;
    m_bytes.insert(m_bytes.end(), i_bytes.begin(), i_bytes.end());
    m_changed.notify_all();
    return {};
  }

 private:
  std::mutex m_mutex;
  std::condition_variable m_changed;
  std::vector<std::byte> m_bytes;
  std::optional<size_t> m_failAfter;
  bool m_open = true;
  size_t m_started = 0U;
  size_t m_done = 0U;
};

}  // namespace iv::host
