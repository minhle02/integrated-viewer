#pragma once

#include "iv/mvu/Step.h"
#include "iv/scrcpy/app/MirrorCmd.h"
#include "iv/scrcpy/app/MirrorMsg.h"
#include "iv/scrcpy/app/MirrorState.h"
#include "iv/scrcpy/core/Geometry.h"

namespace iv::scrcpy {

// The scrcpy viewer: the root feature. It chooses a device and a display,
// starts and stops the mirror, and turns the user's input into control
// messages.
class MirrorUpdate {
 public:
  using State = MirrorState;
  using Msg = MirrorMsg;
  using Out = MirrorCmd;

  static mvu::Step<State, Out> apply(State i_state, const Msg& i_msg);

  // Whether a mirror is being started or runs.
  static bool isActive(const State& i_state);

  // Whether the device picked is ready, and no mirror is active.
  static bool canStart(const State& i_state);

  // Whether the keys of the keyboard go to the device: a mirror runs, and the
  // user has not turned keyboard input off.
  static bool sendsKeys(const State& i_state);

  // Whether the button of the swipe of three fingers shows on: the next press
  // is one, or one is held.
  static bool swipeOn(const State& i_state);

  static VideoSize videoSize(const State& i_state);

  // The size of the display that the picture shows, in its pixels, as the
  // picture is turned: from the list of displays, which can be larger than the
  // video. The video size if the list has none. 0 with no picture.
  static VideoSize displaySize(const State& i_state);
};

}  // namespace iv::scrcpy
