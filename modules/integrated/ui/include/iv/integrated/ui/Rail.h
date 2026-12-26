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

// The narrow bar at the left edge of the window, from the top to the bottom:
// an item for the Integrated and Logcat pages, and the page shown is marked.
// Under them, a little apart, are the buttons of the app. The gear of the
// settings page is always last, at the bottom. It fills the height of the
// current Dear ImGui area, at its left. Room for the buttons is the app's care:
// those that do not fit are cut off.
class Rail {
 public:
  // The index in i_buttons of the button that was pressed, if one was.
  static std::optional<size_t> draw(
      Page i_page, std::span<const RailButton> i_buttons,
      const ui::Look& i_look, const mvu::Dispatch<IntegratedMsg>& i_dispatch);
};

}  // namespace iv::integrated
