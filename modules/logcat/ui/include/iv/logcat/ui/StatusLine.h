#pragma once

#include "iv/logcat/app/AppState.h"
#include "iv/ui/Look.h"

namespace iv::logcat {

// The bar across the bottom: what is open, how far it has got, and what has
// just been done.
class StatusLine {
 public:
  static void draw(const AppState& i_state, const ui::Look& i_look);
};

}  // namespace iv::logcat
