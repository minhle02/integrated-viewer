#pragma once

#include <optional>

#include "iv/scrcpy/core/Geometry.h"

namespace iv::scrcpy {

// Where a picture goes in an area that is not of its shape, and what a point of
// the area is in the picture. The picture keeps its shape, and bars fill the
// rest of the area.
class Letterbox {
 public:
  // The largest rectangle of the shape of i_video that fits in i_area, in the
  // middle of it. Empty if either has no size.
  static Rect fit(const Rect& i_area, const VideoSize& i_video);

  // The pixel of the video that i_point is on, or nothing if it is on a bar.
  static std::optional<VideoPoint> toVideo(const ScreenPoint& i_point,
                                           const Rect& i_area,
                                           const VideoSize& i_video);

  // The pixel of the video nearest to i_point, for any point. A point past an
  // edge gives a pixel of that edge.
  static VideoPoint clampToVideo(const ScreenPoint& i_point, const Rect& i_area,
                                 const VideoSize& i_video);

  // The pixel of a video of i_to that is where i_point is in one of i_from.
  static VideoPoint scale(const VideoPoint& i_point, const VideoSize& i_from,
                          const VideoSize& i_to);
};

}  // namespace iv::scrcpy
