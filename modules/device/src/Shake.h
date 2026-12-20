#pragma once

#include <chrono>
#include <cstddef>
#include <expected>
#include <vector>

#include "iv/adb/Handshake.h"
#include "iv/adb/Stream.h"
#include "iv/base/Error.h"

namespace iv::device {

// Carries a handshake through on a stream.
class Shake {
 public:
  // Returns the bytes that came after the handshake. i_timeout is for all of
  // it.
  static std::expected<std::vector<std::byte>, base::Error> run(
      adb::Stream& o_stream, adb::Handshake& o_handshake,
      const std::chrono::milliseconds i_timeout);
};

}  // namespace iv::device
