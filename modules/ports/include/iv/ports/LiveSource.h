#pragma once

#include <chrono>
#include <cstddef>
#include <expected>
#include <span>

#include "iv/base/Error.h"
#include "iv/base/ReadResult.h"

namespace iv::ports {

// Bytes that arrive as they are made, such as the log of a device. Destroying
// it ends it. One thread at a time reads; any thread may cancel.
class LiveSource {
 public:
  virtual ~LiveSource() = default;

  // Waits at most i_timeout for bytes. After cancel, and once the source has
  // ended, the answer is READ_STATE_END.
  virtual std::expected<base::ReadResult, base::Error> read(
      const std::span<std::byte> o_buffer,
      const std::chrono::milliseconds i_timeout) = 0;

  // Wakes a read that is waiting, and ends those that follow.
  virtual void cancel() = 0;
};

}  // namespace iv::ports
