#pragma once

#include "iv/logcat/app/rows/RowListMsg.h"
#include "iv/logcat/app/rows/RowListOut.h"
#include "iv/logcat/app/rows/RowListState.h"
#include "iv/mvu/Step.h"

namespace iv::logcat {

// Keeps the rows around the view at hand. The rows in view are asked for first.
// Once they are here, a screen more above and below is asked for, and again
// only when the view comes within half a screen of what is held.
class RowListUpdate {
 public:
  using State = RowListState;
  using Msg = RowListMsg;
  using Out = RowListOut;

  static mvu::Step<State, Out> apply(State i_state, const Msg& i_msg);
};

}  // namespace iv::logcat
