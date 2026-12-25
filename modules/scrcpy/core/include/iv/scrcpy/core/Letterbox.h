#pragma once

#include <cstdint>
#include <optional>

#include "iv/scrcpy/core/Geometry.h"

namespace iv::scrcpy {

// Where the picture goes across an area that is wider than it. Up and down, it
// is always in the middle.
enum Align : uint8_t {
  ALIGN_LEFT = 0,
  ALIGN_CENTER,
  ALIGN_RIGHT,
  ALIGN_MAX,
};

// Where a picture goes in an area that is not of its shape, and what a point of
// the area is in the picture. The picture keeps its shape, and bars fill the
// rest of the area.
class Letterbox {
 public:
  // The largest rectangle of the shape of i_video that fits in i_area: across
  // it as i_align says, and in the middle up and down. Empty if either has no
  // size.
  static Rect fit(const Rect& i_area, const VideoSize& i_video,
                  Align i_align = ALIGN_CENTER);

  // The pixel of the video that i_point is on, or nothing if it is on a bar.
  // The picture is where fit puts it.
  static std::optional<VideoPoint> toVideo(const ScreenPoint& i_point,
                                           const Rect& i_area,
                                           const VideoSize& i_video,
                                           Align i_align = ALIGN_CENTER);

  // The pixel of the video nearest to i_point, for any point. A point past an
  // edge gives a pixel of that edge. The picture is where fit puts it.
  static VideoPoint clampToVideo(const ScreenPoint& i_point, const Rect& i_area,
                                 const VideoSize& i_video,
                                 Align i_align = ALIGN_CENTER);

  // The pixel of a video of i_to that is where i_point is in one of i_from.
  static VideoPoint scale(const VideoPoint& i_point, const VideoSize& i_from,
                          const VideoSize& i_to);
};

}  // namespace iv::scrcpy
