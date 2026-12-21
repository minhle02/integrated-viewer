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
};

// In a group of the top bar, in two rows: the device on the first, and under it
// Start, Stop or Retry, and pausing the view.
class StreamControls {
 public:
  static void draw(const StreamControlsInput& i_input, const ui::Look& i_look,
                   const mvu::Dispatch<StreamMsg>& i_dispatch);

  // Stop, Retry or Start, whichever fits, as one button.
  static void actionButton(const StreamState& i_state, const ui::Look& i_look,
                           const mvu::Dispatch<StreamMsg>& i_dispatch);
};

}  // namespace iv::logcat
