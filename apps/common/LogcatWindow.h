#pragma once

#include <string_view>

#include "iv/logcat/app/AppMsg.h"
#include "iv/logcat/app/AppState.h"
#include "iv/logcat/ui/AppView.h"
#include "iv/menubar/app/MenuBarMsg.h"
#include "iv/menubar/app/MenuBarState.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"

namespace iv::apps {

// What the window reads.
struct LogcatWindowInput {
  const menubar::MenuBarState& bar;
  const logcat::AppState& logcat;
  // Whether the app has a way to the devices. Without it, the menu bar has
  // the choice of the theme only.
  bool devices = false;
  // At the left end of the menu bar, from the integrator. Empty: none.
  std::string_view title = {};
};

// The window of the standalone logcat app: the menu bar, the logcat view
// under it, and the dialog of a change of device over them. It is the Logcat
// page of the integrated app, without the rail. It has no page with view
// settings, so its menu bar has no View.
class LogcatWindow {
 public:
  // What a change of device asks while the stream starts or runs.
  static constexpr const char* CHANGE_QUESTION =
      "Changing device will stop the logcat. Are you sure?";

  // Over the whole of the main viewport.
  static logcat::AppViewResult draw(
      const LogcatWindowInput& i_input, const ui::Look& i_look,
      logcat::AppViewMemory& o_memory,
      const mvu::Dispatch<menubar::MenuBarMsg>& i_bar,
      const mvu::Dispatch<logcat::AppMsg>& i_logcat);
};

}  // namespace iv::apps
