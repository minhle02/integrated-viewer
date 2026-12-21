#pragma once

#include <cstdint>
#include <string_view>

#include "iv/mvu/Dispatch.h"
#include "iv/terminal/app/TerminalMsg.h"
#include "iv/terminal/app/TerminalState.h"
#include "iv/terminal/ui/QuickDialog.h"
#include "iv/terminal/ui/ScreenView.h"
#include "iv/ui/Look.h"

namespace iv::terminal {

// What the view of the whole window and the view of a widget both draw. It is
// private to this module. Each part draws in the current Dear ImGui window.
class TerminalParts {
 public:
  static uint32_t packed(const ui::Look& i_look, ui::ColorToken i_token);

  // Stop, Retry or Start, whichever fits.
  static void actionButton(const TerminalState& i_state, const ui::Look& i_look,
                           const mvu::Dispatch<TerminalMsg>& i_dispatch);

  // Root and Unroot, side by side.
  static void rootButtons(const TerminalState& i_state, const ui::Look& i_look,
                          const mvu::Dispatch<TerminalMsg>& i_dispatch);

  // The screen, as a child window i_height high (0: all that is left), or what
  // says why there is none. i_noDeviceNote is said while no device is chosen
  // and no shell was asked for.
  static void screenArea(const TerminalState& i_state, ScreenView& o_screen,
                         std::string_view i_noDeviceNote, float i_height,
                         const ui::Look& i_look,
                         const mvu::Dispatch<TerminalMsg>& i_dispatch);

  // The height that the quick bar takes in a window i_width wide.
  static float quickHeight(const TerminalState& i_state, float i_width,
                           const ui::Look& i_look);

  // The tabs and the buttons of the quick commands, as a child window.
  static void quickBar(const TerminalState& i_state, QuickDialog& o_dialog,
                       const ui::Look& i_look,
                       const mvu::Dispatch<TerminalMsg>& i_dispatch);
};

}  // namespace iv::terminal
