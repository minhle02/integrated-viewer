#pragma once

#include "iv/logcat/app/AppState.h"
#include "iv/ui/Look.h"

namespace iv::logcat {

// What the status line may speak of while nothing is open.
struct StatusLineOffers {
  bool devices = false;
  // Without files, it says that nothing streams, not that no file is open.
  bool files = true;
};

// The bar across the bottom: what is open or streamed, how far it has got, and
// what has just been done.
class StatusLine {
 public:
  static void draw(const AppState& i_state, const StatusLineOffers& i_offers,
                   const ui::Look& i_look);
};

}  // namespace iv::logcat
