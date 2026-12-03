#pragma once

#include "iv/logcat/app/log/LogMsg.h"
#include "iv/logcat/app/log/LogOut.h"
#include "iv/logcat/app/log/LogState.h"
#include "iv/mvu/Step.h"

namespace iv::logcat {

// The log feature: its rows, and the line selected.
class LogUpdate {
 public:
  using State = LogState;
  using Msg = LogMsg;
  using Out = LogOut;

  static mvu::Step<State, Out> apply(State i_state, const Msg& i_msg);
};

}  // namespace iv::logcat
