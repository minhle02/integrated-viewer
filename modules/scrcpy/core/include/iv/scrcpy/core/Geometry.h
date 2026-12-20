#pragma once

#include <cstdint>

namespace iv::scrcpy {

// The size of the pictures of a video, in pixels.
struct VideoSize {
  uint32_t width = 0U;
  uint32_t height = 0U;

  bool operator==(const VideoSize&) const = default;
};

// A pixel of a video.
struct VideoPoint {
  uint32_t x = 0U;
  uint32_t y = 0U;

  bool operator==(const VideoPoint&) const = default;
};

// A point of the screen of the computer, in the units of the window.
struct ScreenPoint {
  float x = 0.0F;
  float y = 0.0F;
};

struct Rect {
  float x = 0.0F;
  float y = 0.0F;
  float width = 0.0F;
  float height = 0.0F;
};

}  // namespace iv::scrcpy
