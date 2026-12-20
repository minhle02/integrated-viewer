#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace iv::ports {

// One packet of video, with the settings that its decoder needs.
struct VideoPacket {
  // Annex B. A config packet that came before is in front of it.
  std::vector<std::byte> bytes;
  uint64_t pts = 0U;  // microseconds
  bool isKeyFrame = false;
  std::string codec;    // such as "avc1.42c01f"
  uint32_t width = 0U;  // the size of the pictures from this packet on
  uint32_t height = 0U;
};

}  // namespace iv::ports
