#pragma once

#include <span>

#include "WidgetLink.h"
#include "iv/integrated/app/IntegratedMsg.h"
#include "iv/integrated/app/IntegratedState.h"
#include "iv/mvu/Dispatch.h"

namespace iv::apps {

// The one rule that gives the chosen device to the widgets.
class HandOver {
 public:
  // Called after the runtimes step, before the view draws. i_links are in the
  // order of integrated::Widget. A widget gets the chosen device when it is not
  // active, has the device ready in its own list, and has another device. Each
  // message that this sends is one that the feature takes, so the next frame
  // sends none. When the set of active widgets differs from the state's, it
  // tells the device bar.
  static void run(const integrated::IntegratedState& i_state,
                  std::span<WidgetLink* const> i_links,
                  const mvu::Dispatch<integrated::IntegratedMsg>& i_integrated);
};

}  // namespace iv::apps
