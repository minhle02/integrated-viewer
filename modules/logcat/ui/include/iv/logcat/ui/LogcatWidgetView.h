#pragma once

#include <optional>

#include "iv/logcat/app/AppMsg.h"
#include "iv/logcat/app/AppState.h"
#include "iv/logcat/ui/QuickFilterBar.h"
#include "iv/logcat/ui/RecentDropDown.h"
#include "iv/logcat/ui/RowTable.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"

namespace iv::logcat {

// All that the widget keeps from frame to frame. None of it is app state.
struct LogcatWidgetMemory {
  QuickFilterMemory quick;
  SuggestMemory suggest;
  RowTableMemory log;
};

// What the loop must do after a frame.
struct LogcatWidgetResult {
  // Something is moving by itself: draw again at once.
  bool animating = false;
  // Draw again after this many seconds even if nothing happens.
  std::optional<double> redrawAfter;
};

// The log as a widget of a larger window: one toolbar row (Start, Stop or
// Retry, and the quick filter), the log with a right-click menu of Copy only,
// and the status line. It fills the Dear ImGui child area that the caller has
// opened, and does not place itself. It does not show or change the filter
// list. It reads the state and sends the messages that AppView does.
class LogcatWidgetView {
 public:
  static LogcatWidgetResult draw(const AppState& i_state,
                                 const ui::Look& i_look,
                                 LogcatWidgetMemory& o_memory,
                                 const mvu::Dispatch<AppMsg>& i_dispatch);
};

}  // namespace iv::logcat
