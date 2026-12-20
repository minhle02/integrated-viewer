#pragma once

#include <chrono>
#include <cstddef>
#include <expected>
#include <span>

#include "iv/base/Error.h"
#include "iv/ports/LiveSource.h"

namespace iv::ports {

// Bytes both ways, such as a socket of a device. One thread may write while
// another reads. Cancelling ends both.
class DeviceChannel : public LiveSource {
 public:
  // Writes all of i_bytes, or fails. Waits at most i_timeout, where the way to
  // the device can say so.
  virtual std::expected<void, base::Error> write(
      const std::span<const std::byte> i_bytes,
      const std::chrono::milliseconds i_timeout) = 0;
};

}  // namespace iv::ports
