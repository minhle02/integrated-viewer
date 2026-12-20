#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>

#include "iv/base/Error.h"

namespace iv::ports {

// One read of a shell: bytes, or how it ended.
struct ShellRead {
  size_t size = 0U;                 // bytes put in the buffer
  std::optional<uint8_t> exitCode;  // the shell exited, with this code
  bool ended = false;               // the connection is gone
  bool timedOut = false;
  std::optional<base::Error> error;  // why the connection broke, if it did
};

// The input and output of one shell on a pty. One thread may write while
// another reads. cancel ends both, and the shell with them.
class ShellChannel {
 public:
  virtual ~ShellChannel() = default;

  // Waits at most i_timeout. A read gives bytes, or timedOut, or ended: not
  // more than one of them.
  virtual ShellRead read(std::span<std::byte> o_buffer,
                         const std::chrono::milliseconds i_timeout) = 0;

  // Writes all of i_bytes, or fails.
  virtual std::expected<void, base::Error> write(
      const std::span<const std::byte> i_bytes,
      const std::chrono::milliseconds i_timeout) = 0;

  // Gives the pty a new size.
  virtual std::expected<void, base::Error> resize(const uint16_t i_cols,
                                                  const uint16_t i_rows) = 0;

  virtual void cancel() = 0;
};

}  // namespace iv::ports
