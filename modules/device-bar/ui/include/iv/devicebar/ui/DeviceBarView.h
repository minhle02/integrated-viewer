#pragma once

#include <optional>
#include <string>

#include "iv/devicebar/app/DeviceBarMsg.h"
#include "iv/devicebar/app/DeviceBarState.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"
#include "iv/ui/Tokens.h"

namespace iv::devicebar {

// What the bar reads.
struct DeviceBarInput {
  const DeviceBarState& state;
  // Whether the app has a way to the devices. Without it, the bar has the
  // choice of the theme only.
  bool devices = true;
};

// The bar across the top of the current area: the word Device and the
// drop-down of the devices, or, when adb cannot be reached, the reason and
// Retry; and at the right end, the choice of the theme.
class DeviceBarView {
 public:
  static void draw(const DeviceBarInput& i_input, const ui::Look& i_look,
                   const mvu::Dispatch<DeviceBarMsg>& i_dispatch);

  // The theme to draw with: the one that i_name names, or with no name, or a
  // name that no theme has, Graphite in the form of the system.
  static ui::ThemeId themeOf(const std::optional<std::string>& i_name,
                             bool i_systemPrefersDark);
};

}  // namespace iv::devicebar
