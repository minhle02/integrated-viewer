#pragma once

#include "iv/logcat/app/copy/CopyMsg.h"
#include "iv/logcat/app/copy/CopyOut.h"
#include "iv/logcat/app/copy/CopyState.h"
#include "iv/mvu/Step.h"

namespace iv::logcat {

// The copy feature: putting selected lines on the clipboard, once all of them
// are at hand.
class CopyUpdate {
 public:
  using State = CopyState;
  using Msg = CopyMsg;
  using Out = CopyOut;

  static mvu::Step<State, Out> apply(State i_state, const Msg& i_msg);
};

}  // namespace iv::logcat
