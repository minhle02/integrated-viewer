#pragma once

#include <cstdint>

#include "iv/logcat/app/stream/StreamMsg.h"
#include "iv/logcat/app/stream/StreamState.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"

namespace iv::logcat {

// Which controls of the devices a view shows.
enum DeviceControls : uint8_t {
  // None: the app cannot reach devices.
  DEVICE_CONTROLS_NONE = 0,
  // The device drop-down, then Start, Stop or Retry, and pause.
  DEVICE_CONTROLS_FULL,
  // Start, Stop or Retry, and pause. Another view chooses the device.
  DEVICE_CONTROLS_NO_CHOOSER,
  DEVICE_CONTROLS_MAX,
};

// What the controls read: the devices and the stream, and whether the log is
// being followed.
struct StreamControlsInput {
  const StreamState& stream;
  bool following = false;
  DeviceControls controls = DEVICE_CONTROLS_FULL;
  // Whether to show New window, which only DEVICE_CONTROLS_NO_CHOOSER has room
  // for, and whether it can be pressed.
  bool newWindow = false;
  bool canFork = false;
};

// In a group of the top bar, in two rows. With the chooser: the device on the
// first, and under it Start, Stop or Retry, and pausing the view. Without it:
// Start, Stop or Retry and pausing on the first, and New window under them.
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
