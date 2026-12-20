#include "StreamChannel.h"

#include <algorithm>
#include <utility>

namespace iv::device {

StreamChannel::StreamChannel(std::unique_ptr<adb::Stream> i_stream,
                             std::vector<std::byte> i_first)
    : m_stream(std::move(i_stream)), m_first(std::move(i_first)) {}

std::expected<base::ReadResult, base::Error> StreamChannel::read(
    const std::span<std::byte> o_buffer,
    const std::chrono::milliseconds i_timeout) {
  if (m_taken < m_first.size()) {
    const size_t count = std::min(o_buffer.size(), m_first.size() - m_taken);
    std::ranges::copy(std::span(m_first).subspan(m_taken, count),
                      o_buffer.begin());
    m_taken += count;
    return base::ReadResult{base::READ_STATE_DATA, count};
  }
  return m_stream->read(o_buffer, i_timeout);
}

std::expected<void, base::Error> StreamChannel::write(
    const std::span<const std::byte> i_bytes,
    const std::chrono::milliseconds /*i_timeout*/) {
  return m_stream->write(i_bytes);
}

void StreamChannel::cancel() { m_stream->cancel(); }

}  // namespace iv::device
