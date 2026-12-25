#pragma once

#include <array>
#include <cstddef>

#include "iv/platform/BrowserVideo.h"
#include "iv/plugin/ui/OverlayPainter.h"

namespace iv::scrcpy {

// The painter of the web. Dear ImGui draws under the video's canvas, so the
// shapes go to the page's canvas over it (BrowserOverlay). They go only when
// they changed: the scene, the picture's rectangle, the look, or a selection.
class BrowserOverlayPainter final : public plugin::OverlayPainter {
 public:
  // i_video is the video of the mirror, which must outlive this object. None:
  // the browser has no decoder, so there is no picture, and nothing is drawn.
  explicit BrowserOverlayPainter(const platform::BrowserVideo* i_video)
      : m_video(i_video) {}

  void paint(const plugin::ScreenFrame& i_frame,
             const plugin::OverlayScene& i_scene,
             const ui::Look& i_look) override;

 private:
  const platform::BrowserVideo* m_video;
  // The list that the page has, and the one of this frame.
  std::array<plugin::OverlayCommands, 2> m_lists;
  size_t m_sent = 0U;
  bool m_anySent = false;
};

}  // namespace iv::scrcpy
