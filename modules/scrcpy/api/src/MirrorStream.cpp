#include "iv/scrcpy/api/MirrorStream.h"

#include <algorithm>
#include <string_view>
#include <utility>

namespace iv::scrcpy {
namespace {

// Bytes that were read are cut off once they are this many, and half or more.
constexpr size_t COMPACT_FROM = size_t{4} << 10U;

}  // namespace

void MirrorStream::setHooks(Hooks i_hooks) {
  std::function<void()> start;
  {
    const std::lock_guard lock(m_mutex);
    m_hooks = std::move(i_hooks);
    if (m_sendStarted) {
      start = m_hooks.startSending;
    }
  }
  if (start) {
    start();
  }
}

void MirrorStream::opened(const bool i_separate) {
  {
    const std::lock_guard lock(m_mutex);
    if (m_state != STREAM_STATE_OPENING) {
      return;
    }
    m_state = STREAM_STATE_OPEN;
    m_separate = i_separate;
  }
  wake();
}

bool MirrorStream::append(const StreamOutput i_output,
                          const std::span<const std::byte> i_bytes) {
  {
    std::unique_lock lock(m_mutex);
    m_changed.wait(lock, [this] {
      return m_state == STREAM_STATE_ENDED ||
             waitingLocked(STREAM_OUTPUT_STDOUT) +
                     waitingLocked(STREAM_OUTPUT_STDERR) <
                 MOST_WAITING;
    });
    if (m_state == STREAM_STATE_ENDED) {
      return false;
    }
    std::string& bytes = m_outputs.at(i_output).bytes;
    for (const std::byte byte : i_bytes) {
      bytes.push_back(static_cast<char>(byte));
    }
  }
  wake();
  return true;
}

void MirrorStream::exited(const int32_t i_code) {
  {
    const std::lock_guard lock(m_mutex);
    m_exitCode = i_code;
  }
  wake();
}

void MirrorStream::end(const StreamFault i_fault, std::string i_message) {
  {
    const std::lock_guard lock(m_mutex);
    if (m_state == STREAM_STATE_ENDED) {
      return;
    }
    m_state = STREAM_STATE_ENDED;
    m_fault = i_fault;
    m_message = std::move(i_message);
  }
  m_changed.notify_all();
  wake();
}

std::optional<bool> MirrorStream::takeToSend(std::string& o_bytes) {
  std::unique_lock lock(m_mutex);
  m_changed.wait(lock, [this] {
    return m_state == STREAM_STATE_ENDED || !m_toSend.empty() ||
           (m_inputClosed && !m_inputEndTaken);
  });
  if (m_state == STREAM_STATE_ENDED) {
    return std::nullopt;
  }
  o_bytes = std::exchange(m_toSend, {});
  if (m_inputClosed) {
    m_inputEndTaken = true;
  }
  return m_inputClosed;
}

StreamState MirrorStream::state() const {
  const std::lock_guard lock(m_mutex);
  return m_state;
}

StreamFault MirrorStream::fault() const {
  const std::lock_guard lock(m_mutex);
  return m_fault;
}

std::string MirrorStream::message() const {
  const std::lock_guard lock(m_mutex);
  return m_message;
}

bool MirrorStream::separate() const {
  const std::lock_guard lock(m_mutex);
  return m_separate;
}

std::optional<int32_t> MirrorStream::exitCode() const {
  const std::lock_guard lock(m_mutex);
  return m_exitCode;
}

size_t MirrorStream::waiting(const StreamOutput i_output) const {
  const std::lock_guard lock(m_mutex);
  return waitingLocked(i_output);
}

bool MirrorStream::drained(const StreamOutput i_output) const {
  const std::lock_guard lock(m_mutex);
  if (waitingLocked(i_output) > 0U) {
    return false;
  }
  // With no shell protocol 2, the errors are in the output.
  return m_state == STREAM_STATE_ENDED ||
         (i_output == STREAM_OUTPUT_STDERR && m_state == STREAM_STATE_OPEN &&
          !m_separate);
}

std::string MirrorStream::take(const StreamOutput i_output,
                               const size_t i_most) {
  std::string out;
  {
    const std::lock_guard lock(m_mutex);
    Output& output = m_outputs.at(i_output);
    const size_t count = std::min(i_most, waitingLocked(i_output));
    out = output.bytes.substr(output.taken, count);
    output.taken += count;
    compact(output);
  }
  m_changed.notify_all();
  return out;
}

std::optional<std::string> MirrorStream::takeLine(
    const StreamOutput i_output) {
  std::optional<std::string> out;
  {
    const std::lock_guard lock(m_mutex);
    Output& output = m_outputs.at(i_output);
    const size_t waiting = waitingLocked(i_output);
    if (const auto end = lineEnd(output)) {
      const size_t start = output.taken;
      size_t size = *end - start;
      if (size > 0U && output.bytes[*end - 1U] == '\r') {
        --size;
      }
      out = output.bytes.substr(start, size);
      output.taken = *end + 1U;
    } else if (waiting >= LONGEST_LINE ||
               (m_state == STREAM_STATE_ENDED && waiting > 0U)) {
      const size_t size = std::min(waiting, LONGEST_LINE);
      out = output.bytes.substr(output.taken, size);
      output.taken += size;
    } else {
      return std::nullopt;
    }
    compact(output);
  }
  m_changed.notify_all();
  return out;
}

bool MirrorStream::hasLine(const StreamOutput i_output) const {
  const std::lock_guard lock(m_mutex);
  const size_t waiting = waitingLocked(i_output);
  return lineEnd(m_outputs.at(i_output)).has_value() ||
         waiting >= LONGEST_LINE ||
         (m_state == STREAM_STATE_ENDED && waiting > 0U);
}

bool MirrorStream::canSend() const {
  const std::lock_guard lock(m_mutex);
  return m_state == STREAM_STATE_OPEN && !m_inputClosed &&
         m_toSend.size() < MOST_TO_SEND;
}

void MirrorStream::send(const std::string_view i_bytes) {
  std::function<void()> start;
  {
    const std::lock_guard lock(m_mutex);
    if (m_state == STREAM_STATE_ENDED || m_inputClosed) {
      return;
    }
    m_toSend.append(i_bytes);
    if (!m_sendStarted) {
      m_sendStarted = true;
      start = m_hooks.startSending;
    }
  }
  m_changed.notify_all();
  if (start) {
    start();
  }
}

void MirrorStream::closeInput() {
  std::function<void()> start;
  {
    const std::lock_guard lock(m_mutex);
    if (m_state == STREAM_STATE_ENDED || m_inputClosed) {
      return;
    }
    m_inputClosed = true;
    if (!m_sendStarted) {
      m_sendStarted = true;
      start = m_hooks.startSending;
    }
  }
  m_changed.notify_all();
  if (start) {
    start();
  }
}

void MirrorStream::close() {
  std::function<void()> cancel;
  {
    const std::lock_guard lock(m_mutex);
    if (m_state != STREAM_STATE_ENDED) {
      m_state = STREAM_STATE_ENDED;
      m_fault = STREAM_FAULT_NONE;
    }
    for (Output& output : m_outputs) {
      output = {};
    }
    m_toSend.clear();
    cancel = m_hooks.cancel;
  }
  m_changed.notify_all();
  if (cancel) {
    cancel();
  }
}

size_t MirrorStream::waitingLocked(const StreamOutput i_output) const {
  const Output& output = m_outputs.at(i_output);
  return output.bytes.size() - output.taken;
}

std::optional<size_t> MirrorStream::lineEnd(const Output& i_output) const {
  // A line longer than LONGEST_LINE comes in pieces: look no further.
  const std::string_view window =
      std::string_view(i_output.bytes)
          .substr(i_output.taken, LONGEST_LINE + 1U);
  const size_t found = window.find('\n');
  if (found == std::string_view::npos) {
    return std::nullopt;
  }
  return i_output.taken + found;
}

void MirrorStream::compact(Output& o_output) {
  if (o_output.taken == o_output.bytes.size()) {
    o_output.bytes.clear();
    o_output.taken = 0U;
  } else if (o_output.taken >= COMPACT_FROM &&
             o_output.taken * 2U >= o_output.bytes.size()) {
    o_output.bytes.erase(0U, o_output.taken);
    o_output.taken = 0U;
  }
}

void MirrorStream::wake() {
  std::function<void()> hook;
  {
    const std::lock_guard lock(m_mutex);
    hook = m_hooks.wake;
  }
  if (hook) {
    hook();
  }
}

}  // namespace iv::scrcpy
