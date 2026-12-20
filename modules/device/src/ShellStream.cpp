#include "ShellStream.h"

#include <algorithm>
#include <utility>

#include "iv/base/ReadResult.h"

namespace iv::device {
namespace {

constexpr size_t READ_SIZE = 16384U;

}  // namespace

ShellStream::ShellStream(std::unique_ptr<ports::DeviceChannel> i_channel)
    : m_channel(std::move(i_channel)), m_incoming(READ_SIZE) {}

ports::ShellRead ShellStream::read(std::span<std::byte> o_buffer,
                                   const std::chrono::milliseconds i_timeout) {
  const auto deadline = std::chrono::steady_clock::now() + i_timeout;
  ports::ShellRead out;
  while (true) {
    // What is waiting goes first, in order.
    while (out.size < o_buffer.size()) {
      if (m_leftTaken < m_left.size()) {
        const size_t count =
            std::min(o_buffer.size() - out.size, m_left.size() - m_leftTaken);
        std::copy_n(m_left.begin() + static_cast<std::ptrdiff_t>(m_leftTaken),
                    count,
                    o_buffer.begin() + static_cast<std::ptrdiff_t>(out.size));
        m_leftTaken += count;
        out.size += count;
        continue;
      }
      if (m_exit) {
        break;
      }
      auto packet = m_reader.next();
      if (!packet) {
        break;
      }
      if (packet->id == adb::SHELL_PACKET_ID_EXIT) {
        m_exit = packet->data.empty() ? uint8_t{0}
                                      : static_cast<uint8_t>(packet->data[0]);
      } else if (packet->id == adb::SHELL_PACKET_ID_STDOUT ||
                 packet->id == adb::SHELL_PACKET_ID_STDERR) {
        // A pty sends stderr as stdout.
        m_left = std::move(packet->data);
        m_leftTaken = 0U;
      }
    }
    if (out.size > 0U) {
      return out;
    }
    if (m_exit) {
      out.exitCode = m_exit;
      out.ended = true;
      return out;
    }
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
        deadline - std::chrono::steady_clock::now());
    const auto result = m_channel->read(
        m_incoming, std::max(left, std::chrono::milliseconds(0)));
    if (!result) {
      out.ended = true;
      out.error = result.error();
      return out;
    }
    if (result->state == base::READ_STATE_END) {
      out.ended = true;
      return out;
    }
    if (result->state == base::READ_STATE_TIMEOUT) {
      out.timedOut = true;
      return out;
    }
    m_reader.feed(std::span<const std::byte>(m_incoming).first(result->size));
  }
}

std::expected<void, base::Error> ShellStream::write(
    const std::span<const std::byte> i_bytes,
    const std::chrono::milliseconds i_timeout) {
  const std::lock_guard lock(m_writeMutex);
  return m_channel->write(
      adb::ShellPacket::encode(adb::SHELL_PACKET_ID_STDIN, i_bytes), i_timeout);
}

std::expected<void, base::Error> ShellStream::resize(const uint16_t i_cols,
                                                     const uint16_t i_rows) {
  const std::lock_guard lock(m_writeMutex);
  return m_channel->write(adb::ShellPacket::windowSize(i_cols, i_rows),
                          std::chrono::milliseconds(0));
}

void ShellStream::cancel() { m_channel->cancel(); }

}  // namespace iv::device
