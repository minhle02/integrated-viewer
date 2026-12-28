#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string>

#include "iv/integrated/app/IntegratedMsg.h"
#include "iv/integrated/app/IntegratedState.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"

namespace iv::integrated {

// A button of the rail that is no page: it is never marked, and the app
// decides what a press does.
struct RailButton {
  // The icon as UTF-8 text, as ui/Icons.h has them.
  std::string icon;
  // Under the icon, and in the tooltip.
  std::string title;
};

// A rail page of a plugin: an item of the rail, marked while it shows.
struct RailPage {
  std::string icon;  // as UTF-8
  std::string title;
  PluginPageRef page;
};

// The narrow bar at the left edge of the window, from the top to the bottom:
// an item for the Integrated and Logcat pages, then one for each page of the
// plugins (a window whose first page is Logcat has no Integrated item), and the
// page shown is marked. Under them, a little apart, are the buttons of the app.
// The gear of the settings page is always last, at the bottom. It fills the
// height of the current Dear ImGui area, at its left.
//
// The pages of the plugins that do not fit over the buttons and the gear go
// into More, the last of them: a menu, marked while one of its pages shows.
// Room for the buttons is the app's care: those that do not fit are cut off.
class Rail {
 public:
  // The most items of the plugins' pages that the rail shows when they all
  // fit, More aside.
  static size_t fittingPages(float i_height, std::span<const RailPage> i_pages,
                             std::span<const RailButton> i_buttons,
                             Page i_home = PAGE_INTEGRATED);

  // The index in i_buttons of the button that was pressed, if one was.
  static std::optional<size_t> draw(
      const IntegratedState& i_state, std::span<const RailPage> i_pages,
      std::span<const RailButton> i_buttons, const ui::Look& i_look,
      const mvu::Dispatch<IntegratedMsg>& i_dispatch);
};

}  // namespace iv::integrated
