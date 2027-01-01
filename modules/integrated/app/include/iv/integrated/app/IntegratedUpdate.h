#pragma once

#include "iv/integrated/app/IntegratedCmd.h"
#include "iv/integrated/app/IntegratedMsg.h"
#include "iv/integrated/app/IntegratedState.h"
#include "iv/mvu/Step.h"

namespace iv::integrated {

// The shell: the root feature of the pages of the integrated app. It holds the
// page shown and the layout of the Integrated page.
class IntegratedUpdate {
 public:
  using State = IntegratedState;
  using Msg = IntegratedMsg;
  using Out = IntegratedCmd;

  static mvu::Step<State, Out> apply(State i_state, const Msg& i_msg);

  // The widgets that i_layout shows.
  static WidgetSet widgetsOf(Layout i_layout);
  // Whether the page shown has a view of the log.
  static bool showsLog(const State& i_state);
  // What a change to i_layout stops: the widgets that it takes away and that
  // are active. The stream of the logcat widget goes on in the Logcat page,
  // so it never stops.
  static WidgetSet stopping(const State& i_state, Layout i_layout);
};

}  // namespace iv::integrated
