#pragma once

#include "iv/logcat/app/time/TimeMsg.h"
#include "iv/logcat/app/time/TimeOut.h"
#include "iv/logcat/app/time/TimeState.h"
#include "iv/mvu/Step.h"

namespace iv::logcat {

// The time filter: what the user enters, the days of the log, and the limits
// that the engine has. Before it gives limits to the engine, it always asks for
// the days: they say whether From is later than To, and an engine that does not
// know the question does not know the limits either.
class TimeUpdate {
 public:
  using State = TimeState;
  using Msg = TimeMsg;
  using Out = TimeOut;

  static mvu::Step<State, Out> apply(State i_state, const Msg& i_msg);

  // Whether the engine has limits now.
  static bool isOn(const State& i_state);

  // Whether something is entered that is not applied, nor on its way.
  static bool isStaged(const State& i_state);
};

}  // namespace iv::logcat
