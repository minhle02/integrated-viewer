#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <utility>

#include "iv/base/Error.h"
#include "iv/base/ReadResult.h"
#include "iv/ports/DeviceChannel.h"

namespace iv::ports {

// Where the bytes of a read of a process come from.
enum ProcessOutput : uint8_t {
  PROCESS_OUTPUT_STDOUT = 0,
  PROCESS_OUTPUT_STDERR,
  PROCESS_OUTPUT_MAX,
};

// One read of a process: bytes of one output, or how it ended.
struct ProcessRead {
  size_t size = 0U;  // bytes put in the buffer
  ProcessOutput from = PROCESS_OUTPUT_STDOUT;
  std::optional<int32_t> exitCode;  // the process exited, with this code
  bool ended = false;               // no more bytes come
  bool timedOut = false;
  std::optional<base::Error> error;  // why the connection broke, if it did
};

// A command of a device with no pty: its input, its two outputs and its exit
// code. One thread may write while another reads. cancel ends both, and the
// command with them.
class ProcessChannel {
 public:
  virtual ~ProcessChannel() = default;

  // Waits at most i_timeout. A read gives bytes, or timedOut, or ended: not
  // more than one of them.
  virtual ProcessRead read(std::span<std::byte> o_buffer,
                           std::chrono::milliseconds i_timeout) = 0;
  // Writes all of i_bytes to the command's input, or fails.
  virtual std::expected<void, base::Error> write(
      std::span<const std::byte> i_bytes,
      std::chrono::milliseconds i_timeout) = 0;
  // Ends the command's input. Does nothing where the way to the device cannot
  // say so.
  virtual std::expected<void, base::Error> closeInput(
      std::chrono::milliseconds i_timeout) = 0;
  // False where the errors come in the output, and no exit code comes: a
  // device with no shell protocol 2.
  virtual bool separate() const = 0;
  virtual void cancel() = 0;
};

// A process of a plain connection, with no packets: all of it is output, and
// it has no exit code. Also the socket of a device as a process.
class PlainProcess final : public ProcessChannel {
 public:
  explicit PlainProcess(std::unique_ptr<DeviceChannel> i_channel)
      : m_channel(std::move(i_channel)) {}

  ProcessRead read(const std::span<std::byte> o_buffer,
                   const std::chrono::milliseconds i_timeout) override {
    ProcessRead out;
    const auto result = m_channel->read(o_buffer, i_timeout);
    if (!result) {
      out.ended = true;
      out.error = result.error();
    } else if (result->state == base::READ_STATE_END) {
      out.ended = true;
    } else if (result->state == base::READ_STATE_TIMEOUT) {
      out.timedOut = true;
    } else {
      out.size = result->size;
    }
    return out;
  }
  std::expected<void, base::Error> write(
      const std::span<const std::byte> i_bytes,
      const std::chrono::milliseconds i_timeout) override {
    return m_channel->write(i_bytes, i_timeout);
  }
  std::expected<void, base::Error> closeInput(
      const std::chrono::milliseconds /*i_timeout*/) override {
    return {};
  }
  bool separate() const override { return false; }
  void cancel() override { m_channel->cancel(); }

 private:
  std::unique_ptr<DeviceChannel> m_channel;
};

}  // namespace iv::ports
