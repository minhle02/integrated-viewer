#pragma once

#include "iv/mvu/Step.h"
#include "iv/terminal/app/TerminalCmd.h"
#include "iv/terminal/app/TerminalMsg.h"
#include "iv/terminal/app/TerminalState.h"

namespace iv::terminal {

// The terminal: the root feature. It chooses a device, runs the state machine
// of a shell and of the restart of the daemon, and edits the quick commands.
class TerminalUpdate {
 public:
  using State = TerminalState;
  using Msg = TerminalMsg;
  using Out = TerminalCmd;

  static mvu::Step<State, Out> apply(State i_state, const Msg& i_msg);

  // Whether a shell is being opened or runs.
  static bool isActive(const State& i_state);

  static bool isRunning(const State& i_state);

  // Whether the device picked is ready, no shell is active, and the daemon does
  // not restart.
  static bool canStart(const State& i_state);

  // Whether the device picked is ready, and the daemon does not restart.
  static bool canRestartAdbd(const State& i_state);
};

}  // namespace iv::terminal
