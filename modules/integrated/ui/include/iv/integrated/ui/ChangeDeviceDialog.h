#pragma once

#include "iv/integrated/app/IntegratedMsg.h"
#include "iv/integrated/app/IntegratedState.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"

namespace iv::integrated {

// The question that a change of device asks while a widget is active. It is
// open while the state has a pending device. Yes confirms. No, Escape, and a
// click outside the dialog cancel.
class ChangeDeviceDialog {
 public:
  static void draw(const IntegratedState& i_state, const ui::Look& i_look,
                   const mvu::Dispatch<IntegratedMsg>& i_dispatch);
};

}  // namespace iv::integrated
