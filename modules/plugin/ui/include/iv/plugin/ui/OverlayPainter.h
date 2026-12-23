#pragma once

#include <optional>

#include "iv/plugin/core/Geometry.h"
#include "iv/plugin/core/OverlayScene.h"
#include "iv/plugin/core/PluginDevice.h"
#include "iv/ui/Look.h"

namespace iv::plugin {

// Where the overlay is in this frame: the rectangle of the picture on the
// screen, in UI units, and the display that it shows.
struct ScreenFrame {
  Rect picture;
  ScreenInfo display;
  // The mouse over the picture, in UI units. None when it is not over it.
  std::optional<Point> mouse;
};

// Draws the overlay over the picture: the shapes of each plugin in the order
// of the slots, then the rectangle of a selection, then its cross.
class OverlayPainter {
 public:
  OverlayPainter() = default;
  OverlayPainter(const OverlayPainter&) = delete;
  OverlayPainter& operator=(const OverlayPainter&) = delete;
  virtual ~OverlayPainter() = default;

  virtual void paint(const ScreenFrame& i_frame, const OverlayScene& i_scene,
                     const ui::Look& i_look) = 0;
};

// The painter of the desktop: Dear ImGui, in the draw list of the window that
// holds the picture, cut to the picture.
class ImGuiOverlayPainter final : public OverlayPainter {
 public:
  void paint(const ScreenFrame& i_frame, const OverlayScene& i_scene,
             const ui::Look& i_look) override;
};

}  // namespace iv::plugin
