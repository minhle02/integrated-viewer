#pragma once

#include <chrono>
#include <cstddef>
#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <vector>

#include "iv/adb/ShellPacket.h"
#include "iv/ports/DeviceChannel.h"
#include "iv/ports/ShellChannel.h"

namespace iv::device {

// A shell of protocol 2 on a stream of the adb server: it cuts what arrives
// into packets, and wraps what is written in packets.
class ShellStream final : public ports::ShellChannel {
 public:
  explicit ShellStream(std::unique_ptr<ports::DeviceChannel> i_channel);

  ports::ShellRead read(std::span<std::byte> o_buffer,
                        const std::chrono::milliseconds i_timeout) override;

  std::expected<void, base::Error> write(
      const std::span<const std::byte> i_bytes,
      const std::chrono::milliseconds i_timeout) override;

  std::expected<void, base::Error> resize(const uint16_t i_cols,
                                          const uint16_t i_rows) override;

  void cancel() override;

 private:
  std::unique_ptr<ports::DeviceChannel> m_channel;

  // Only the reading thread uses these.
  adb::ShellPacketReader m_reader;
  std::vector<std::byte> m_incoming;  // the buffer of the channel's reads
  std::vector<std::byte> m_left;      // of a packet that did not fit the buffer
  size_t m_leftTaken = 0U;
  std::optional<uint8_t> m_exit;  // read, but not yet given

  std::mutex m_writeMutex;
};

}  // namespace iv::device
