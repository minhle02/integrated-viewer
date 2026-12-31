#pragma once

#include "iv/config/app/ConfigCmd.h"
#include "iv/config/app/ConfigMsg.h"
#include "iv/config/app/ConfigState.h"
#include "iv/mvu/Step.h"

namespace iv::config {

// The export and import windows. It is pure: files, the clipboard and the
// store are reached through its commands.
class ConfigUpdate {
 public:
  using State = ConfigState;
  using Msg = ConfigMsg;
  using Out = ConfigCmd;

  static mvu::Step<State, Out> apply(State i_state, Msg i_msg);
};

}  // namespace iv::config
