#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <vector>

#include "iv/adb/ShellPacket.h"
#include "iv/ports/DeviceChannel.h"
#include "iv/ports/ProcessChannel.h"

namespace iv::device {

// A command of shell protocol 2 with no pty, on a stream of the adb server: it
// cuts what arrives into packets of stdout, stderr and the exit code, and
// wraps what is written in packets.
class ProcessStream final : public ports::ProcessChannel {
 public:
  explicit ProcessStream(std::unique_ptr<ports::DeviceChannel> i_channel);

  ports::ProcessRead read(std::span<std::byte> o_buffer,
                          std::chrono::milliseconds i_timeout) override;
  std::expected<void, base::Error> write(
      std::span<const std::byte> i_bytes,
      std::chrono::milliseconds i_timeout) override;
  std::expected<void, base::Error> closeInput(
      std::chrono::milliseconds i_timeout) override;
  bool separate() const override;
  void cancel() override;

 private:
  std::unique_ptr<ports::DeviceChannel> m_channel;

  // Only the reading thread uses these.
  adb::ShellPacketReader m_reader;
  std::vector<std::byte> m_incoming;  // the buffer of the channel's reads
  std::vector<std::byte> m_left;      // of a packet that did not fit the buffer
  size_t m_leftTaken = 0U;
  ports::ProcessOutput m_leftFrom = ports::PROCESS_OUTPUT_STDOUT;
  std::optional<int32_t> m_exit;  // read, but not yet given

  std::mutex m_writeMutex;
};

}  // namespace iv::device
