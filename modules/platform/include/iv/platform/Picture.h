#pragma once

#include <cstdint>
#include <vector>

namespace iv::platform {

// One decoded picture in the planar layout of I420: the whole of the luma, then
// the chroma planes at half the width and height. Each plane is packed, with no
// padding between its rows.
struct Picture {
  uint32_t width = 0U;
  uint32_t height = 0U;
  std::vector<uint8_t> y;
  std::vector<uint8_t> u;
  std::vector<uint8_t> v;
};

}  // namespace iv::platform
