#pragma once

#include "iv/logcat/app/AppMsg.h"
#include "iv/logcat/app/AppState.h"
#include "iv/logcat/app/Cmd.h"
#include "iv/mvu/Step.h"

namespace iv::logcat {

// The root of the app: it hands each message to its feature, and turns what the
// features ask for into commands.
class AppUpdate {
 public:
  using State = AppState;
  using Msg = AppMsg;
  using Out = Cmd;

  static mvu::Step<State, Out> apply(State i_state, const Msg& i_msg);

  // Whether the log can open in a new window: it is a stream with its
  // capture, running or stopped.
  static bool canFork(const State& i_state);

  // Whether files and folders may be dropped on the log: no stream starts or
  // runs, and no files load.
  static bool canDrop(const State& i_state);
};

}  // namespace iv::logcat
