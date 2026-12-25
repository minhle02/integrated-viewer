#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "iv/scrcpy/core/Geometry.h"
#include "iv/ui/Look.h"

namespace iv::scrcpy {

// What the views tell the overlay in each frame.
struct OverlayFrame {
  bool enabled = false;      // a mirror runs
  bool panelOpen = false;    // the user shows the window of the plugins
  bool overlayShown = true;  // the overlay button
  // The display that the picture shows, in its pixels, as the picture is
  // turned. 0: no picture.
  uint32_t displayWidth = 0U;
  uint32_t displayHeight = 0U;
};

enum OverlayInput : uint8_t {
  OVERLAY_INPUT_PRESS = 0,
  OVERLAY_INPUT_MOVE,
  OVERLAY_INPUT_RELEASE,
  OVERLAY_INPUT_WHEEL,
  OVERLAY_INPUT_HOVER,  // a move with no button
  OVERLAY_INPUT_MAX,
};

// The mouse on the picture, before it goes to the device.
struct OverlayPointer {
  OverlayInput kind = OVERLAY_INPUT_MOVE;
  ScreenPoint at;      // UI units
  Rect picture;        // where the picture is, in UI units
  float steps = 0.0F;  // a wheel: down is positive
};

// What floats over the picture: the drawing of the plugins, and their window
// while the user has it open. Each part has a default that does nothing.
class Overlay {
 public:
  Overlay() = default;
  Overlay(const Overlay&) = delete;
  Overlay& operator=(const Overlay&) = delete;
  virtual ~Overlay() = default;

  // Called in each frame, after the picture. i_bounds is the area of the
  // picture, which the window stays in. paint and pointer of the next frame
  // use the display size of this one.
  virtual void draw(const Rect& i_bounds, const OverlayFrame& i_frame,
                    const ui::Look& i_look) = 0;

  // In the window of the picture, after it: the drawing of the plugins.
  // i_mouse: where the mouse is, when it is over the picture.
  virtual void paint(const Rect& /*i_picture*/,
                     const std::optional<ScreenPoint>& /*i_mouse*/,
                     const ui::Look& /*i_look*/) {}
  // Before an event of the mouse goes to the device. True: a plugin took it,
  // and the device must not get it.
  virtual bool pointer(const OverlayPointer& /*i_event*/) { return false; }
  // Esc was pressed. True: it ended a capture, and must not go to the device.
  virtual bool escape() { return false; }
  // Whether the toolbar shows the overlay button: a plugin can draw.
  virtual bool hasOverlay() const { return false; }
  // What the picture area says about the overlay, such as who has the mouse.
  virtual std::optional<std::string> statusNote() const { return std::nullopt; }
};

}  // namespace iv::scrcpy
