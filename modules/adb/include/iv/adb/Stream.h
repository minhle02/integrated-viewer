#pragma once

#include <chrono>
#include <cstddef>
#include <expected>
#include <span>

#include "iv/base/Error.h"
#include "iv/base/ReadResult.h"

namespace iv::adb {

// One connection to the adb server. Destroying it closes it. One thread at a
// time reads and writes; any thread may cancel.
class Stream {
 public:
  virtual ~Stream() = default;

  // Waits at most i_timeout for bytes. After cancel, and once the other side
  // has closed, the answer is READ_STATE_END.
  virtual std::expected<base::ReadResult, base::Error> read(
      const std::span<std::byte> o_buffer,
      const std::chrono::milliseconds i_timeout) = 0;

  // Writes all of i_bytes, or fails.
  virtual std::expected<void, base::Error> write(
      const std::span<const std::byte> i_bytes) = 0;

  // Wakes a read or write that is waiting, and ends those that follow.
  virtual void cancel() = 0;
};

}  // namespace iv::adb
