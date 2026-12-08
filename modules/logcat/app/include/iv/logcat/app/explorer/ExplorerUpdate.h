#pragma once

#include "iv/logcat/app/explorer/ExplorerMsg.h"
#include "iv/logcat/app/explorer/ExplorerOut.h"
#include "iv/logcat/app/explorer/ExplorerState.h"
#include "iv/mvu/Step.h"

namespace iv::logcat {

// The explorer feature: the folders the user opened, what is in them, which
// files are ticked, and the deletion of folders of caches.
class ExplorerUpdate {
 public:
  using State = ExplorerState;
  using Msg = ExplorerMsg;
  using Out = ExplorerOut;

  static mvu::Step<State, Out> apply(State i_state, const Msg& i_msg);
};

}  // namespace iv::logcat
