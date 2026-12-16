#include "iv/host/FrameWriter.h"

#include <algorithm>
#include <array>
#include <optional>
#include <span>
#include <utility>

namespace iv::host {
namespace {

// The header of a frame, and its payload after it, as one write.
std::vector<std::byte> bytesOf(const uint8_t i_kind,
                               const std::span<const std::byte> i_payload) {
  const auto length = static_cast<uint32_t>(i_payload.size());
  // Sized at once: GCC 14 at -O3 takes push_back after reserve for a free of
  // memory that is not from the heap, and -Werror makes that an error.
  std::vector<std::byte> bytes(FRAME_HEADER_BYTES + i_payload.size());
  for (uint32_t i = 0U; i < 4U; ++i) {
    bytes[i] = static_cast<std::byte>((length >> (8U * i)) & 0xFFU);
  }
  bytes[4U] = static_cast<std::byte>(i_kind);
  std::ranges::copy(i_payload,
                    std::span(bytes).subspan(FRAME_HEADER_BYTES).begin());
  return bytes;
}

}  // namespace

FrameWriter::FrameWriter(ports::PipeOut& i_out, OnBroken i_onBroken,
                         const FrameWriterLimits i_limits)
    : m_out(i_out),
      m_onBroken(std::move(i_onBroken)),
      m_limits(i_limits),
      m_thread([this] { run(); }) {}

FrameWriter::~FrameWriter() { finish(); }

bool FrameWriter::send(const FrameKind i_kind,
                       std::vector<std::byte> i_payload) {
  if (i_payload.size() > m_limits.maxPayload) {
    return false;
  }
  {
    const std::scoped_lock lock(m_mutex);
    if (m_broken || m_finishing) {
      return false;
    }
    m_frames.push_back(Frame{i_kind, std::move(i_payload)});
  }
  m_wake.notify_one();
  return true;
}

void FrameWriter::sendLog(LogRecord i_record) {
  {
    const std::scoped_lock lock(m_mutex);
    if (m_broken || m_finishing) {
      return;
    }
    if (m_logs.size() >= m_limits.logCapacity) {
      ++m_dropped;
      return;
    }
    i_record.dropped = m_dropped;
    m_dropped = 0U;
    m_logs.push_back(std::move(i_record));
  }
  m_wake.notify_one();
}

void FrameWriter::finish() {
  {
    const std::scoped_lock lock(m_mutex);
    m_finishing = true;
  }
  m_wake.notify_one();
  if (m_thread.joinable()) {
    m_thread.join();
  }
}

void FrameWriter::run() {
  while (true) {
    std::optional<Frame> frame;
    std::optional<LogRecord> log;
    {
      std::unique_lock lock(m_mutex);
      m_wake.wait(lock, [this] {
        return m_finishing || !m_frames.empty() || !m_logs.empty();
      });
      if (m_frames.empty() && m_logs.empty()) {
        return;  // finishing, and nothing is left
      }
      // One of each in turn, so that neither starves the other.
      if (!m_logs.empty()) {
        log = std::move(m_logs.front());
        m_logs.pop_front();
      }
      if (!m_frames.empty()) {
        frame = std::move(m_frames.front());
        m_frames.pop_front();
      }
    }
    if (log && !write(FRAME_KIND_LOG_MESSAGE, LogWire::encode(*log))) {
      return;
    }
    if (frame && !write(frame->kind, frame->payload)) {
      return;
    }
  }
}

bool FrameWriter::write(const uint8_t i_kind,
                        const std::span<const std::byte> i_payload) {
  const auto written = m_out.write(bytesOf(i_kind, i_payload));
  if (written) {
    return true;
  }
  {
    const std::scoped_lock lock(m_mutex);
    m_broken = true;
    m_frames.clear();
    m_logs.clear();
  }
  m_onBroken(written.error());
  return false;
}

}  // namespace iv::host
