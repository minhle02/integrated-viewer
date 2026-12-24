#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <span>
#include <string>

#include "iv/integrated/app/IntegratedMsg.h"
#include "iv/integrated/app/IntegratedState.h"
#include "iv/integrated/ui/Rail.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"
#include "iv/ui/Tokens.h"

namespace iv::integrated {

// The pages. The app gives these. Each fills the current Dear ImGui child
// area, under the device bar, which the view has opened for it.
struct Pages {
  std::function<void()> integrated;
  std::function<void()> logcat;
};

// The whole window: the rail at the left, with the app's buttons under its
// pages; at its right the device bar, and under it the page shown; and over
// them the dialog of a change of device.
// Ctrl+1 and Ctrl+2 (⌘1 and ⌘2 on macOS) pick the pages, unless a dialog is
// open.
class ShellView {
 public:
  // The theme to draw with: the one that i_name names, or with no name, or a
  // name that no theme has, Graphite in the form of the system.
  static ui::ThemeId themeOf(const std::optional<std::string>& i_name,
                             bool i_systemPrefersDark);

  // The index in i_buttons of the button of the rail that was pressed in this
  // frame, if one was. The view does nothing else with a press.
  static std::optional<size_t> draw(
      const IntegratedState& i_state, const ui::Look& i_look,
      const mvu::Dispatch<IntegratedMsg>& i_dispatch, const Pages& i_pages,
      std::span<const RailButton> i_buttons = {});
};

}  // namespace iv::integrated
