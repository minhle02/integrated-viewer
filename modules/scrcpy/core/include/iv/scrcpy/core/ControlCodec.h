#pragma once

#include <cstddef>
#include <vector>

#include "iv/scrcpy/core/ControlMessage.h"

namespace iv::scrcpy {

// The bytes of a control message, in the layout of scrcpy 4.1 (control_msg.c of
// the scrcpy source). It does no I/O.
class ControlCodec {
 public:
  // The most bytes of text that the server takes in one message.
  static constexpr size_t LARGEST_TEXT = 300U;

  static std::vector<std::byte> encode(const ControlMessage& i_message);

  // Asks the server for a new video from a key frame. Only the mirror sends
  // it, when its decoder is behind: it is not a message of the app.
  static std::vector<std::byte> resetVideo();
};

}  // namespace iv::scrcpy
