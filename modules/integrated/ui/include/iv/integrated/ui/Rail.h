#pragma once

#include "iv/integrated/app/IntegratedMsg.h"
#include "iv/integrated/app/IntegratedState.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"

namespace iv::integrated {

// The narrow bar at the left edge of the window, from the top to the bottom:
// one item for each page, and the page shown is marked. It fills the height of
// the current Dear ImGui area, at its left.
class Rail {
 public:
  static void draw(Page i_page, const ui::Look& i_look,
                   const mvu::Dispatch<IntegratedMsg>& i_dispatch);
};

}  // namespace iv::integrated
