#pragma once

#include <vector>

#include "iv/platform/BrowserVideo.h"
#include "iv/scrcpy/core/Geometry.h"
#include "iv/scrcpy/ui/Screen.h"

namespace iv::scrcpy {

// Moves the video canvas of the page to where the picture goes. The browser
// draws the pictures itself: this only places the canvas, with a hole for each
// window of Dear ImGui that is over the picture.
class WebScreen final : public Screen {
 public:
  // i_video may be null, for a browser that cannot decode. It must outlive this
  // object.
  // i_viewerWindow is the name of the window of Dear ImGui that holds the
  // picture, and does not cut it.
  explicit WebScreen(platform::BrowserVideo* o_video,
                     const char* const i_viewerWindow = "scrcpy")
      : m_video(o_video), m_viewerWindow(i_viewerWindow) {}

  // Keeps the rectangle for afterFrame. Hides the canvas if i_dimmed: the end
  // banner is drawn by Dear ImGui under the canvas.
  void draw(const Rect& i_rect, bool i_dimmed) override;
  void hide() override;

  // Called after the view, when every window of the frame has its place. Puts
  // the canvas at the rectangle that draw kept, with a hole for each visible
  // window of Dear ImGui over it, apart from the viewer's own: pop-ups,
  // tooltips, the window of the plugins. It calls the page only when
  // something changed.
  void afterFrame();

 private:
  // The windows of Dear ImGui that cut the canvas.
  std::vector<platform::VideoHole> holes(const Rect& i_picture) const;

  platform::BrowserVideo* m_video;
  const char* m_viewerWindow;
  bool m_pending = false;  // draw was called since the last afterFrame
  bool m_shown = false;
  Rect m_rect;    // asked for by draw
  Rect m_placed;  // the page has it
  float m_displayWidth = 0.0F;
  float m_displayHeight = 0.0F;
  std::vector<platform::VideoHole> m_holes;
};

}  // namespace iv::scrcpy
