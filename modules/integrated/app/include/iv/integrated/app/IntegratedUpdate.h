#pragma once

#include <string>

#include "iv/integrated/app/IntegratedCmd.h"
#include "iv/integrated/app/IntegratedMsg.h"
#include "iv/integrated/app/IntegratedState.h"
#include "iv/mvu/Step.h"

namespace iv::integrated {

// The shell: the root feature of the integrated app. It holds the page shown
// and the chosen device, and asks before a change of device stops a widget
// that is active.
// What it wants done, it puts in its commands.
class IntegratedUpdate {
 public:
  using State = IntegratedState;
  using Msg = IntegratedMsg;
  using Out = IntegratedCmd;

  static mvu::Step<State, Out> apply(State i_state, const Msg& i_msg);

  // Whether a new device takes effect at once: no widget is active.
  static bool canChange(const State& i_state);

  // Whether i_serial is in the list of devices, and ready.
  static bool isReady(const State& i_state, const std::string& i_serial);
};

}  // namespace iv::integrated
