#pragma once

#include "iv/integrated/app/IntegratedMsg.h"
#include "iv/integrated/app/IntegratedState.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"

namespace iv::integrated {

// The section "Integrated layout" of the View panel: a picture of each layout,
// where each widget goes, with the layout now marked. A click on a picture
// sends LayoutPicked.
class LayoutPicker {
 public:
  // Draws in the current Dear ImGui window, the open View panel. True when the
  // user picked a layout, so that the panel closes.
  static bool draw(Layout i_layout, const ui::Look& i_look,
                   const mvu::Dispatch<IntegratedMsg>& i_dispatch);
};

}  // namespace iv::integrated
