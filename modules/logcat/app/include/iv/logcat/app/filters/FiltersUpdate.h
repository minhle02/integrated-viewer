#pragma once

#include "iv/logcat/app/filters/FiltersMsg.h"
#include "iv/logcat/app/filters/FiltersOut.h"
#include "iv/logcat/app/filters/FiltersState.h"
#include "iv/mvu/Step.h"

namespace iv::logcat {

// The filters feature: the user's filters, and giving them to the engine. A
// change that needs the files read waits for Apply, apart from a level button.
class FiltersUpdate {
 public:
  using State = FiltersState;
  using Msg = FiltersMsg;
  using Out = FiltersOut;

  static mvu::Step<State, Out> apply(State i_state, const Msg& i_msg);
};

}  // namespace iv::logcat
