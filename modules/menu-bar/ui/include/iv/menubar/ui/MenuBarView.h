#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include "iv/menubar/app/MenuBarMsg.h"
#include "iv/menubar/app/MenuBarState.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"
#include "iv/ui/Tokens.h"

namespace iv::menubar {

// What a page puts in the View panel of the bar.
struct ViewPanel {
  // Draws the view settings of the page in the open panel, and sends what the
  // user does there to the page's own runtime. True: the user chose, and the
  // panel closes. Empty: the page has no view settings, and View is off.
  std::function<bool(const ui::Look&)> draw = {};
  // The tooltip of View while it is off.
  std::string_view offReason = {};
};

// Where the app's ADB connections go, for the chip beside the title.
enum RemoteChip : uint8_t {
  REMOTE_CHIP_NONE = 0,  // the server of this machine: no chip
  REMOTE_CHIP_LOADING,   // a remote source that is not connected yet
  REMOTE_CHIP_ON,
  REMOTE_CHIP_FAILED,  // a remote source that will not connect by itself
  REMOTE_CHIP_MAX,
};

// What the bar reads.
struct MenuBarInput {
  const MenuBarState& state;
  // Whether the app has a way to the devices. Without it, the bar has no
  // device group.
  bool devices = true;
  // At the left end, from the integrator. Empty: none.
  std::string_view title = {};
  // The panel of the page shown. Null: the app has no View button.
  const ViewPanel* view = nullptr;
  RemoteChip remote = REMOTE_CHIP_NONE;
};

// The bar across the top of the current area. At the left end, the title, and
// the chip of a remote ADB source. At
// the right end: the device group, which is the drop-down of the devices, or,
// when adb cannot be reached, the drop-down, Retry and the reason; a divider;
// then View and the drop-down of the themes.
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
