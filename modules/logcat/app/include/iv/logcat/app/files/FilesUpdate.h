#pragma once

#include "iv/logcat/app/files/FilesMsg.h"
#include "iv/logcat/app/files/FilesOut.h"
#include "iv/logcat/app/files/FilesState.h"
#include "iv/mvu/Step.h"

namespace iv::logcat {

// The files feature: choosing files, putting them in order, opening and closing
// them, and following their load.
class FilesUpdate {
 public:
  using State = FilesState;
  using Msg = FilesMsg;
  using Out = FilesOut;

  static mvu::Step<State, Out> apply(State i_state, const Msg& i_msg);
};

}  // namespace iv::logcat
