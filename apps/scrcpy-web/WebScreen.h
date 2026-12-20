#pragma once

#include "iv/platform/BrowserVideo.h"
#include "iv/scrcpy/core/Geometry.h"
#include "iv/scrcpy/ui/Screen.h"

namespace iv::scrcpy {

// Moves the video canvas of the page to where the picture goes. The browser
// draws the pictures itself: this only places the canvas.
class WebScreen final : public Screen {
 public:
  // i_video may be null, for a browser that cannot decode. It must outlive this
  // object.
  explicit WebScreen(platform::BrowserVideo* o_video) : m_video(o_video) {}

  // Hides the canvas if i_dimmed, or while a pop-up of Dear ImGui is open: a
  // pop-up, and the banner of the end, are drawn by Dear ImGui under the
  // canvas. Else it places the canvas, if something changed.
  void draw(const Rect& i_rect, bool i_dimmed) override;
  void hide() override;

 private:
  platform::BrowserVideo* m_video;
  bool m_shown = false;
  Rect m_rect;
  float m_displayWidth = 0.0F;
  float m_displayHeight = 0.0F;
};

}  // namespace iv::scrcpy
