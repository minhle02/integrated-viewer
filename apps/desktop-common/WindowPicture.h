#pragma once

#include <filesystem>
#include <functional>

#include "iv/menubar/app/MenuBarUpdate.h"
#include "iv/mvu/Runtime.h"
#include "iv/ui/Window.h"

namespace iv::desktop {

// A picture of a window, for --screenshot.
class WindowPicture {
 public:
  // Draws the window, once the devices are known or the time is out, then sets
  // up the rest with i_setUp, and saves it. False, with why on stderr after
  // i_program's name: there is no picture.
  static bool save(ui::Window& o_window,
                   const mvu::Runtime<menubar::MenuBarUpdate>& i_runtime,
                   const std::filesystem::path& i_picture,
                   const std::function<void()>& i_draw,
                   const std::function<bool()>& i_setUp, const char* i_program);
};

}  // namespace iv::desktop
