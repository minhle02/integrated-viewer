#pragma once

#include "iv/logcat/app/stream/StreamMsg.h"
#include "iv/logcat/app/stream/StreamState.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"

namespace iv::logcat {

// What the controls read: the devices and the stream, and whether the log is
// being followed.
struct StreamControlsInput {
  const StreamState& stream;
  bool following = false;
  // Whether to show New window, and whether it can be pressed.
  bool newWindow = false;
  bool canFork = false;
};

// In a group of the top bar, in two rows: Start, Stop or Retry and pausing the
// view on the first, and New window under them. The device bar of the app
// chooses the device.
class StreamControls {
 public:
  // Whether New window was pressed.
  static bool draw(const StreamControlsInput& i_input, const ui::Look& i_look,
                   const mvu::Dispatch<StreamMsg>& i_dispatch);

  // Stop, Retry or Start, whichever fits, as one button.
  static void actionButton(const StreamState& i_state, const ui::Look& i_look,
                           const mvu::Dispatch<StreamMsg>& i_dispatch);
};

}  // namespace iv::logcat
