#pragma once

#include "iv/integrated/app/IntegratedMsg.h"
#include "iv/integrated/app/IntegratedState.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"

namespace iv::integrated {

// The bar across the top of the window: the device drop-down for all three
// widgets, or, when adb cannot be reached, the reason and Retry.
class DeviceBar {
 public:
  static void draw(const IntegratedState& i_state, const ui::Look& i_look,
                   const mvu::Dispatch<IntegratedMsg>& i_dispatch);
};

}  // namespace iv::integrated
