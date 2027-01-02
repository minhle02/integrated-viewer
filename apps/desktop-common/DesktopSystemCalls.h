#pragma once

#include "WindowSystemAccess.h"
#include "iv/ui/Window.h"

namespace iv::desktop {

// What the plugins reach of a desktop system: its save dialog, and its browser.
class DesktopSystemCalls {
 public:
  // The window must outlive the calls.
  static apps::WindowSystemAccess::Calls make(ui::Window& i_window);
};

}  // namespace iv::desktop
