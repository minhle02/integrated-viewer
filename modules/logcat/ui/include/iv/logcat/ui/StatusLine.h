#pragma once

#include "iv/logcat/app/AppState.h"
#include "iv/ui/Look.h"

namespace iv::logcat {

// The bar across the bottom: what is open or streamed, how far it has got, and
// what has just been done.
class StatusLine {
 public:
  // i_offersDevices says whether to speak of devices while nothing is open.
  static void draw(const AppState& i_state, const bool i_offersDevices,
                   const ui::Look& i_look);
};

}  // namespace iv::logcat
