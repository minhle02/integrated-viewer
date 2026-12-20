#pragma once

#include <cstdint>
#include <string>

namespace iv::scrcpy {

// What to mirror.
struct MirrorRequest {
  std::string serial;
  uint32_t displayId = 0U;
  // The longest side of the pictures, in pixels. 0 keeps the size of the
  // screen.
  uint32_t maxSize = 0U;
  // What the news of this mirror is told with: the asker's own number.
  uint64_t ticket = 0U;
};

}  // namespace iv::scrcpy
