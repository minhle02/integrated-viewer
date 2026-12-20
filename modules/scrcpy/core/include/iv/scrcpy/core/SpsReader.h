#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace iv::scrcpy {

// What an SPS says that the app needs.
struct SpsInfo {
  uint32_t width = 0U;  // of the pictures, with the crop taken off
  uint32_t height = 0U;
  std::string codec;  // as WebCodecs names it, such as "avc1.42c01f"
};

// Reads the SPS of H.264 video, in the config packet of the server: the video
// size without a decoder, and the codec string that a browser's decoder needs.
class SpsReader {
 public:
  // i_config is Annex B: NAL units after start codes. Nothing if it has no SPS
  // that can be read.
  static std::optional<SpsInfo> read(const std::span<const std::byte> i_config);
};

}  // namespace iv::scrcpy
