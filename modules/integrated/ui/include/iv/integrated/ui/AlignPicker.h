#pragma once

#include "iv/integrated/app/IntegratedMsg.h"
#include "iv/integrated/app/IntegratedState.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"

namespace iv::integrated {

// The section "Picture alignment" of the View panel, under the layouts: a row
// for each mirror of the layout, with Left, Center and Right. A click sends
// AlignPicked. The panel stays open.
class AlignPicker {
 public:
  // Draws in the current Dear ImGui window, the open View panel: a divider,
  // the header, then the rows.
  static void draw(const IntegratedState& i_state, const ui::Look& i_look,
                   const mvu::Dispatch<IntegratedMsg>& i_dispatch);
};

}  // namespace iv::integrated
