#pragma once

#include "iv/integrated/app/IntegratedCmd.h"
#include "iv/integrated/app/IntegratedMsg.h"
#include "iv/integrated/app/IntegratedState.h"
#include "iv/mvu/Step.h"

namespace iv::integrated {

// The shell: the root feature of the pages of the integrated app. It holds the
// page shown. It gives no commands.
class IntegratedUpdate {
 public:
  using State = IntegratedState;
  using Msg = IntegratedMsg;
  using Out = IntegratedCmd;

  static mvu::Step<State, Out> apply(State i_state, const Msg& i_msg);
};

}  // namespace iv::integrated
