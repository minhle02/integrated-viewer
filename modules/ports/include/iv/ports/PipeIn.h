#pragma once

#include <cstddef>
#include <expected>
#include <span>

#include "iv/base/Error.h"

namespace iv::ports {

// The end of a pipe that bytes come out of, such as the stdin of a program.
// One thread reads it.
class PipeIn {
 public:
  virtual ~PipeIn() = default;

  // Waits for bytes and reads at most o_buffer.size() of them into o_buffer.
  // Returns how many, which is 0 only when the other side has closed.
  virtual std::expected<size_t, base::Error> read(
      std::span<std::byte> o_buffer) = 0;

  // Makes a read that waits, and every read after it, give 0 as at the end of
  // the pipe. Any thread may call it, and it may be called again.
  virtual void cancel() = 0;
};

}  // namespace iv::ports
