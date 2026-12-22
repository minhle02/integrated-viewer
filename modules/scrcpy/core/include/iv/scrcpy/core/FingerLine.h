#pragma once

#include <array>
#include <cstddef>

#include "iv/scrcpy/core/Geometry.h"

namespace iv::scrcpy {

// A move in a video, in pixels, which can be a part of one.
struct VideoStep {
  float x = 0.0F;
  float y = 0.0F;

  bool operator==(const VideoStep&) const = default;
};

// Where the fingers of a swipe of three fingers are. They are on a line at
// right angles to the drag, as the fingers of a hand that swipes: a row for a
// drag up or down, a column for a drag to the side, a slant for a slant. The
// middle finger is at the mouse.
class FingerLine {
 public:
  static constexpr size_t FINGERS = 3U;
  // The distance between two fingers next to each other, in pixels of the
  // video.
  static constexpr float SPACING = 100.0F;

  // Whether a drag from i_from to i_to is long enough to tell its direction: 1
  // in 100 of the long side of the video, and 1 pixel at least.
  static bool knowsDirection(const VideoPoint& i_from, const VideoPoint& i_to,
                             const VideoSize& i_video);

  // The step from one finger to the next, across a drag from i_from to i_to.
  // Its x is never below 0, so a line has one step for each direction. A row
  // if the two points are the same.
  static VideoStep across(const VideoPoint& i_from, const VideoPoint& i_to);

  // The move of the whole line at i_at that keeps each finger inside the
  // video: none if they are inside. On an axis where the line is longer than
  // the video, the line goes to the middle of it.
  static VideoStep fit(const VideoPoint& i_at, const VideoStep& i_step,
                       const VideoSize& i_video);

  // The fingers of the line at i_at, moved by i_shift, each kept inside the
  // video.
  static std::array<VideoPoint, FINGERS> fingers(const VideoPoint& i_at,
                                                 const VideoStep& i_step,
                                                 const VideoStep& i_shift,
                                                 const VideoSize& i_video);
};

}  // namespace iv::scrcpy
