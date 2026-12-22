#include "iv/scrcpy/core/FingerLine.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace iv::scrcpy {
namespace {

// A drag tells its direction after this part of the long side of the video.
constexpr float DIRECTION_PART = 100.0F;

// The move on one axis that keeps a line from i_middle - i_half to i_middle +
// i_half inside the pixels from 0 to i_side - 1.
float fitAxis(const float i_middle, const float i_half, const uint32_t i_side) {
  const float last = i_side == 0U ? 0.0F : static_cast<float>(i_side - 1U);
  if (2.0F * i_half > last) {
    return last / 2.0F - i_middle;
  }
  if (i_middle - i_half < 0.0F) {
    return i_half - i_middle;
  }
  if (i_middle + i_half > last) {
    return last - (i_middle + i_half);
  }
  return 0.0F;
}

// The nearest pixel of a side of i_side pixels.
uint32_t pixelOf(const float i_value, const uint32_t i_side) {
  if (i_side == 0U) {
    return 0U;
  }
  const float last = static_cast<float>(i_side - 1U);
  return static_cast<uint32_t>(std::lround(std::clamp(i_value, 0.0F, last)));
}

}  // namespace

bool FingerLine::knowsDirection(const VideoPoint& i_from,
                                const VideoPoint& i_to,
                                const VideoSize& i_video) {
  const float longSide =
      static_cast<float>(std::max(i_video.width, i_video.height));
  const float least = std::max(1.0F, longSide / DIRECTION_PART);
  const float dx = static_cast<float>(i_to.x) - static_cast<float>(i_from.x);
  const float dy = static_cast<float>(i_to.y) - static_cast<float>(i_from.y);
  return std::hypot(dx, dy) >= least;
}

VideoStep FingerLine::across(const VideoPoint& i_from, const VideoPoint& i_to) {
  const float dx = static_cast<float>(i_to.x) - static_cast<float>(i_from.x);
  const float dy = static_cast<float>(i_to.y) - static_cast<float>(i_from.y);
  const float length = std::hypot(dx, dy);
  if (length == 0.0F) {
    return {SPACING, 0.0F};
  }
  // At right angles to the drag: (-dy, dx), turned so that x is not below 0.
  VideoStep step{-dy / length * SPACING, dx / length * SPACING};
  if (step.x < 0.0F || (step.x == 0.0F && step.y < 0.0F)) {
    step = {-step.x, -step.y};
  }
  return step;
}

VideoStep FingerLine::fit(const VideoPoint& i_at, const VideoStep& i_step,
                          const VideoSize& i_video) {
  // The outer fingers are one step from the middle one, on each side.
  return {
      fitAxis(static_cast<float>(i_at.x), std::abs(i_step.x), i_video.width),
      fitAxis(static_cast<float>(i_at.y), std::abs(i_step.y), i_video.height)};
}

std::array<VideoPoint, FingerLine::FINGERS> FingerLine::fingers(
    const VideoPoint& i_at, const VideoStep& i_step, const VideoStep& i_shift,
    const VideoSize& i_video) {
  std::array<VideoPoint, FINGERS> out;
  for (size_t index = 0U; index < FINGERS; ++index) {
    // -1, 0 and 1 steps from the middle finger.
    const float steps = static_cast<float>(index) - 1.0F;
    out[index] = {
        pixelOf(static_cast<float>(i_at.x) + i_shift.x + steps * i_step.x,
                i_video.width),
        pixelOf(static_cast<float>(i_at.y) + i_shift.y + steps * i_step.y,
                i_video.height)};
  }
  return out;
}

}  // namespace iv::scrcpy
