#pragma once

#include <string_view>

#include "iv/menubar/app/MenuBarMsg.h"
#include "iv/menubar/app/MenuBarState.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"

namespace iv::menubar {

// The question that a change of device asks while a feature is active. It is
// open while the state has a pending device. Yes confirms. No, Escape, and a
// click outside the dialog cancel.
class ChangeDeviceDialog {
 public:
  // i_question is the app's text, which names what a change stops.
  static void draw(const MenuBarState& i_state, std::string_view i_question,
                   const ui::Look& i_look,
                   const mvu::Dispatch<MenuBarMsg>& i_dispatch);
};

}  // namespace iv::menubar
