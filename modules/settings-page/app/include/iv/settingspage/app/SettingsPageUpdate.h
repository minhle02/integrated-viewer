#pragma once

#include "iv/mvu/Step.h"
#include "iv/settingspage/app/SettingsPageCmd.h"
#include "iv/settingspage/app/SettingsPageMsg.h"
#include "iv/settingspage/app/SettingsPageState.h"

namespace iv::settingspage {

// The settings page: the search, the red fields, and the log that is open.
// What it wants done with the options and the plugins, it puts in its
// commands.
class SettingsPageUpdate {
 public:
  using State = SettingsPageState;
  using Msg = SettingsPageMsg;
  using Out = SettingsPageCmd;

  static mvu::Step<State, Out> apply(State i_state, const Msg& i_msg);
};

}  // namespace iv::settingspage
