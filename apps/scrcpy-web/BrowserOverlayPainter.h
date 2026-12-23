#pragma once

#include <array>
#include <cstddef>

#include "iv/plugin/ui/OverlayPainter.h"

namespace iv::scrcpy {

// The painter of the web. Dear ImGui draws under the video's canvas, so the
// shapes go to the page's canvas over it (BrowserOverlay). They go only when
// they changed: the scene, the picture's rectangle, the look, or a selection.
class BrowserOverlayPainter final : public plugin::OverlayPainter {
 public:
  void paint(const plugin::ScreenFrame& i_frame,
             const plugin::OverlayScene& i_scene,
             const ui::Look& i_look) override;

 private:
  // The list that the page has, and the one of this frame.
  std::array<plugin::OverlayCommands, 2> m_lists;
  size_t m_sent = 0U;
  bool m_anySent = false;
};

}  // namespace iv::scrcpy
