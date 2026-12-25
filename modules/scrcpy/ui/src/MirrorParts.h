#pragma once

#include <cstdint>
#include <string_view>

#include "iv/mvu/Dispatch.h"
#include "iv/scrcpy/app/MirrorMsg.h"
#include "iv/scrcpy/app/MirrorState.h"
#include "iv/scrcpy/core/Geometry.h"
#include "iv/scrcpy/core/Letterbox.h"
#include "iv/scrcpy/ui/Overlay.h"
#include "iv/scrcpy/ui/Screen.h"
#include "iv/ui/Look.h"

namespace iv::scrcpy {

// What the view of the whole window and the view of a widget both draw. It is
// private to this module. Each part draws in the current Dear ImGui window.
class MirrorParts {
 public:
  static bool isRunning(const MirrorState& i_state);
  static bool isStopped(const MirrorState& i_state);
  // What the overlay gets in this frame.
  static OverlayFrame overlayFrame(const MirrorState& i_state);
  static uint32_t packed(const ui::Look& i_look, ui::ColorToken i_token);

  // The drop-down of the display.
  static void displayChooser(const MirrorState& i_state, const ui::Look& i_look,
                             const mvu::Dispatch<MirrorMsg>& i_dispatch);

  // Stop, Retry or Start, whichever fits.
  static void actionButton(const MirrorState& i_state, const ui::Look& i_look,
                           const mvu::Dispatch<MirrorMsg>& i_dispatch);

  // The button of the swipe of three fingers, in the middle of the toolbar, or
  // after what is before it if there is no room.
  static void swipeButton(const MirrorState& i_state, const ui::Look& i_look,
                          const mvu::Dispatch<MirrorMsg>& i_dispatch);

  // The buttons at the right end of the toolbar: the keyboard, and with an
  // overlay the plugins, and the overlay button if a plugin can draw. The keys
  // of the device (Back, Home, Recent apps) are a plugin: navigation.
  static void rightButtons(const MirrorState& i_state, const Overlay* i_overlay,
                           const ui::Look& i_look,
                           const mvu::Dispatch<MirrorMsg>& i_dispatch);

  // The area of the picture, as a child window i_height high (0: all that is
  // left): the picture, the drawing of the overlay, and the input, or what
  // says why there is none. i_idleNote is said while no mirror was asked for.
  // i_align puts the picture across the area. Gives the area.
  static Rect area(const MirrorState& i_state, Screen& o_screen,
                   Overlay* o_overlay, std::string_view i_idleNote,
                   float i_height, const ui::Look& i_look,
                   const mvu::Dispatch<MirrorMsg>& i_dispatch,
                   Align i_align = ALIGN_CENTER);

  // The note of the overlay, such as who has the mouse, as a box on the line:
  // the icon, the words, and the Esc key.
  static void overlayNote(std::string_view i_text, const ui::Look& i_look);
};

}  // namespace iv::scrcpy
