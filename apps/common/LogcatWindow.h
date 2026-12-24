#pragma once

#include "iv/devicebar/app/DeviceBarMsg.h"
#include "iv/devicebar/app/DeviceBarState.h"
#include "iv/logcat/app/AppMsg.h"
#include "iv/logcat/app/AppState.h"
#include "iv/logcat/ui/AppView.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"

namespace iv::apps {

// What the window reads.
struct LogcatWindowInput {
  const devicebar::DeviceBarState& bar;
  const logcat::AppState& logcat;
  // Whether the app has a way to the devices. Without it, the device bar has
  // the choice of the theme only.
  bool devices = false;
};

// The window of the standalone logcat app: the device bar, the logcat view
// under it, and the dialog of a change of device over them. It is the Logcat
// page of the integrated app, without the rail.
class LogcatWindow {
 public:
  // What a change of device asks while the stream starts or runs.
  static constexpr const char* CHANGE_QUESTION =
      "Changing device will stop the logcat. Are you sure?";

  // Over the whole of the main viewport.
  static logcat::AppViewResult draw(
      const LogcatWindowInput& i_input, const ui::Look& i_look,
      logcat::AppViewMemory& o_memory,
      const mvu::Dispatch<devicebar::DeviceBarMsg>& i_bar,
      const mvu::Dispatch<logcat::AppMsg>& i_logcat);
};

}  // namespace iv::apps
