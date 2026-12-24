#pragma once

#include <optional>
#include <string>

#include "iv/menubar/app/MenuBarMsg.h"
#include "iv/menubar/app/MenuBarState.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"
#include "iv/ui/Tokens.h"

namespace iv::menubar {

// What the bar reads.
struct MenuBarInput {
  const MenuBarState& state;
  // Whether the app has a way to the devices. Without it, the bar has the
  // choice of the theme only.
  bool devices = true;
};

// The bar across the top of the current area: the word Device and the
// drop-down of the devices, or, when adb cannot be reached, the reason and
// Retry; and at the right end, the choice of the theme.
class MenuBarView {
 public:
  static void draw(const MenuBarInput& i_input, const ui::Look& i_look,
                   const mvu::Dispatch<MenuBarMsg>& i_dispatch);

  // The theme to draw with: the one that i_name names, or with no name, or a
  // name that no theme has, Graphite in the form of the system.
  static ui::ThemeId themeOf(const std::optional<std::string>& i_name,
                             bool i_systemPrefersDark);
};

}  // namespace iv::menubar
