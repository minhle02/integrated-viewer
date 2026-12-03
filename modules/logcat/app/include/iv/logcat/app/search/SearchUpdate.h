#pragma once

#include "iv/logcat/app/search/SearchMsg.h"
#include "iv/logcat/app/search/SearchOut.h"
#include "iv/logcat/app/search/SearchState.h"
#include "iv/mvu/Step.h"

namespace iv::logcat {

// The search feature: entering a pattern, following the search, and its list of
// results.
class SearchUpdate {
 public:
  using State = SearchState;
  using Msg = SearchMsg;
  using Out = SearchOut;

  static mvu::Step<State, Out> apply(State i_state, const Msg& i_msg);
};

}  // namespace iv::logcat
