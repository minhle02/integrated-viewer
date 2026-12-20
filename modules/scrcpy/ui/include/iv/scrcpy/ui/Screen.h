#pragma once

#include "iv/scrcpy/core/Geometry.h"

namespace iv::scrcpy {

// Puts the newest picture in a rectangle of the window. Each target gives one.
// Called on the UI thread, during the Dear ImGui frame.
class Screen {
 public:
  virtual ~Screen() = default;

  // i_rect is where the picture goes, in Dear ImGui's coordinates. It already
  // keeps the shape of the video. i_dimmed: the mirror has ended.
  virtual void draw(const Rect& i_rect, bool i_dimmed) = 0;

  // Nothing of the picture shows, such as while there is no picture to show.
  virtual void hide() = 0;
};

}  // namespace iv::scrcpy
