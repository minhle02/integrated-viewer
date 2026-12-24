#pragma once

#include <string>

#include "iv/devicebar/app/DeviceBarCmd.h"
#include "iv/devicebar/app/DeviceBarMsg.h"
#include "iv/devicebar/app/DeviceBarState.h"
#include "iv/mvu/Step.h"

namespace iv::devicebar {

// The device bar: the root feature of the device choice of an app. It holds the
// chosen device, and asks before a change of device stops a feature that is
// active. It knows the features only as links, by number. What it wants done,
// it puts in its commands.
class DeviceBarUpdate {
 public:
  using State = DeviceBarState;
  using Msg = DeviceBarMsg;
  using Out = DeviceBarCmd;

  static mvu::Step<State, Out> apply(State i_state, const Msg& i_msg);

  // Whether a new device takes effect at once: no link is active.
  static bool canChange(const State& i_state);

  // Whether i_serial is in the list of devices, and ready.
  static bool isReady(const State& i_state, const std::string& i_serial);
};

}  // namespace iv::devicebar
