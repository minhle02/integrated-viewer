#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>

#include "iv/base/Error.h"

namespace iv::ports {

// Random-access, read-only bytes, such as one log file.
// Offsets are uint64_t because size_t is only 32 bits on WASM.
class ByteSource {
 public:
  virtual ~ByteSource() = default;

  virtual uint64_t size() const = 0;

  // Fills o_buffer from i_offset and returns the number of bytes read, which
  // is 0 at or past the end.
  virtual std::expected<size_t, base::Error> read(
      const uint64_t i_offset, const std::span<std::byte> o_buffer) = 0;
};

}  // namespace iv::ports
