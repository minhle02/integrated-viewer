#pragma once

#include <cstddef>
#include <expected>
#include <span>

#include "iv/base/Error.h"

namespace iv::ports {

// The end of a pipe that bytes go into, such as the stdout of a program. One
// thread writes it.
class PipeOut {
 public:
  virtual ~PipeOut() = default;

  // Waits until all of i_bytes is in the pipe, or fails. A short write is not
  // seen here.
  virtual std::expected<void, base::Error> write(
      std::span<const std::byte> i_bytes) = 0;
};

}  // namespace iv::ports
