#pragma once

#include "iv/logcat/app/stream/StreamMsg.h"
#include "iv/logcat/app/stream/StreamOut.h"
#include "iv/logcat/app/stream/StreamState.h"
#include "iv/mvu/Step.h"

namespace iv::logcat {

// The stream feature: choosing a device, starting and stopping its log, and
// following how that goes.
class StreamUpdate {
 public:
  using State = StreamState;
  using Msg = StreamMsg;
  using Out = StreamOut;

  static mvu::Step<State, Out> apply(State i_state, const Msg& i_msg);

  // Whether a stream is what is shown, running or not.
  static bool isShown(const State& i_state);

  // Whether a stream is being started or is running.
  static bool isActive(const State& i_state);

  // Whether the device picked can be streamed from.
  static bool canStart(const State& i_state);
};

}  // namespace iv::logcat
