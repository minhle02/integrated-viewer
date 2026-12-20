#pragma once

#include <cstddef>
#include <vector>

#include "iv/scrcpy/core/ControlMessage.h"

namespace iv::scrcpy {

// The bytes of a control message, in the layout of scrcpy 3.1 (control_msg.c of
// the scrcpy source). It does no I/O.
class ControlCodec {
 public:
  // The most bytes of text that the server takes in one message.
  static constexpr size_t LARGEST_TEXT = 300U;

  static std::vector<std::byte> encode(const ControlMessage& i_message);
};

}  // namespace iv::scrcpy
