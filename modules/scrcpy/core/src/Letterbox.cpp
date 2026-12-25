#include "iv/scrcpy/core/Letterbox.h"

#include <algorithm>
#include <cmath>

namespace iv::scrcpy {
namespace {

bool isEmpty(const Rect& i_area, const VideoSize& i_video) {
  return i_video.width == 0U || i_video.height == 0U || i_area.width <= 0.0F ||
         i_area.height <= 0.0F;
}

// The pixel at i_offset of a rectangle of i_extent units, for a video of
// i_pixels pixels. i_offset may be outside the rectangle.
uint32_t pixelOf(const float i_offset, const float i_extent,
                 const uint32_t i_pixels) {
  const float scaled =
      std::floor(i_offset * static_cast<float>(i_pixels) / i_extent);
  const float last = static_cast<float>(i_pixels - 1U);
  return static_cast<uint32_t>(std::clamp(scaled, 0.0F, last));
}

// How much of the free width goes at the left of the picture.
float leftShare(const Align i_align) {
  switch (i_align) {
    case ALIGN_LEFT:
      return 0.0F;
    case ALIGN_RIGHT:
      return 1.0F;
    case ALIGN_CENTER:
    case ALIGN_MAX:
      break;
  }
  return 0.5F;
}

}  // namespace

Rect Letterbox::fit(const Rect& i_area, const VideoSize& i_video,
                    const Align i_align) {
  if (isEmpty(i_area, i_video)) {
    return {i_area.x, i_area.y, 0.0F, 0.0F};
  }
  const float scale =
      std::min(i_area.width / static_cast<float>(i_video.width),
               i_area.height / static_cast<float>(i_video.height));
  const float width = static_cast<float>(i_video.width) * scale;
  const float height = static_cast<float>(i_video.height) * scale;
  return {i_area.x + (i_area.width - width) * leftShare(i_align),
          i_area.y + (i_area.height - height) / 2.0F, width, height};
}

std::optional<VideoPoint> Letterbox::toVideo(const ScreenPoint& i_point,
                                             const Rect& i_area,
                                             const VideoSize& i_video,
                                             const Align i_align) {
  const Rect picture = fit(i_area, i_video, i_align);
  if (picture.width <= 0.0F || i_point.x < picture.x || i_point.y < picture.y ||
      i_point.x >= picture.x + picture.width ||
      i_point.y >= picture.y + picture.height) {
    return std::nullopt;
  }
  return clampToVideo(i_point, i_area, i_video, i_align);
}

VideoPoint Letterbox::clampToVideo(const ScreenPoint& i_point,
                                   const Rect& i_area, const VideoSize& i_video,
                                   const Align i_align) {
  const Rect picture = fit(i_area, i_video, i_align);
  if (picture.width <= 0.0F) {
    return {};
  }
  return {pixelOf(i_point.x - picture.x, picture.width, i_video.width),
          pixelOf(i_point.y - picture.y, picture.height, i_video.height)};
}

VideoPoint Letterbox::scale(const VideoPoint& i_point, const VideoSize& i_from,
                            const VideoSize& i_to) {
  if (i_from.width == 0U || i_from.height == 0U || i_to.width == 0U ||
      i_to.height == 0U) {
    return {};
  }
  const auto map = [](const uint32_t i_value, const uint32_t i_old,
                      const uint32_t i_new) {
    // Rounded to the nearest pixel, and kept in the new picture.
    const uint64_t mapped =
        (static_cast<uint64_t>(i_value) * i_new + i_old / 2U) / i_old;
    return static_cast<uint32_t>(std::min<uint64_t>(mapped, i_new - 1U));
  };
  return {map(i_point.x, i_from.width, i_to.width),
          map(i_point.y, i_from.height, i_to.height)};
}

}  // namespace iv::scrcpy
