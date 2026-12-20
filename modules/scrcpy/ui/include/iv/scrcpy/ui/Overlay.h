#pragma once

#include "iv/scrcpy/core/Geometry.h"
#include "iv/ui/Look.h"

namespace iv::scrcpy {

// A window that floats over the picture. It is drawn after the picture, in the
// frame, only while the user has it open.
class Overlay {
 public:
  Overlay() = default;
  Overlay(const Overlay&) = delete;
  Overlay& operator=(const Overlay&) = delete;
  virtual ~Overlay() = default;

  // i_bounds is the area of the picture, which the window stays in. i_enabled:
  // a mirror runs.
  virtual void draw(const Rect& i_bounds, bool i_enabled,
                    const ui::Look& i_look) = 0;
};

}  // namespace iv::scrcpy
