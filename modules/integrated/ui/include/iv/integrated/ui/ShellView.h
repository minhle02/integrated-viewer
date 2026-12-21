#pragma once

#include <functional>

#include "iv/integrated/app/IntegratedMsg.h"
#include "iv/integrated/app/IntegratedState.h"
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

// The whole window: the rail at the left; at its right the device bar, and
// under it the page shown; and over them the dialog of a change of device.
// Ctrl+1 and Ctrl+2 (⌘1 and ⌘2 on macOS) pick the pages, unless a dialog is
// open.
class ShellView {
 public:
  // The theme to draw with: the one chosen, or, for SYSTEM, the system's.
  static ui::ThemeMode modeOf(ThemeChoice i_choice, bool i_systemPrefersDark);

  static void draw(const IntegratedState& i_state, const ui::Look& i_look,
                   const mvu::Dispatch<IntegratedMsg>& i_dispatch,
                   const Pages& i_pages);
};

}  // namespace iv::integrated
