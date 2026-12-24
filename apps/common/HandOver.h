#pragma once

#include <span>

#include "FeatureLink.h"
#include "iv/devicebar/app/DeviceBarMsg.h"
#include "iv/devicebar/app/DeviceBarState.h"
#include "iv/mvu/Dispatch.h"

namespace iv::apps {

// The one rule that gives the chosen device to the features.
class HandOver {
 public:
  // Called after the runtimes step, before the view draws. i_links are in the
  // app's order, at most devicebar::MAX_LINKS. A feature gets the chosen device
  // when it is not active, has the device ready in its own list, and has
  // another device. Each message that this sends is one that the feature
  // takes, so the next frame sends none. When the set of active links differs
  // from the state's, it tells the device bar.
  static void run(const devicebar::DeviceBarState& i_state,
                  std::span<FeatureLink* const> i_links,
                  const mvu::Dispatch<devicebar::DeviceBarMsg>& i_bar);
};

}  // namespace iv::apps
