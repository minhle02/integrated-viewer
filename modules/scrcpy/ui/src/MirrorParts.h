#pragma once

#include <cstdint>
#include <string_view>

#include "iv/mvu/Dispatch.h"
#include "iv/scrcpy/app/MirrorMsg.h"
#include "iv/scrcpy/app/MirrorState.h"
#include "iv/scrcpy/core/Geometry.h"
#include "iv/scrcpy/ui/Screen.h"
#include "iv/ui/Look.h"

namespace iv::scrcpy {

// What the view of the whole window and the view of a widget both draw. It is
// private to this module. Each part draws in the current Dear ImGui window.
class MirrorParts {
 public:
  static bool isRunning(const MirrorState& i_state);
  static bool isStopped(const MirrorState& i_state);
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

  // The buttons at the right end of the toolbar: Back, Home, Recent apps, the
  // keyboard, and the plugins if i_hasOverlay.
  static void rightButtons(const MirrorState& i_state, bool i_hasOverlay,
                           const ui::Look& i_look,
                           const mvu::Dispatch<MirrorMsg>& i_dispatch);

  // The area of the picture, as a child window i_height high (0: all that is
  // left): the picture and its input, or what says why there is none.
  // i_idleNote is said while no mirror was asked for. Gives the area.
  static Rect area(const MirrorState& i_state, Screen& o_screen,
                   std::string_view i_idleNote, float i_height,
                   const ui::Look& i_look,
                   const mvu::Dispatch<MirrorMsg>& i_dispatch);
};

}  // namespace iv::scrcpy
