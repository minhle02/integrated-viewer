#pragma once

#include <optional>

#include "iv/logcat/app/AppMsg.h"
#include "iv/logcat/app/AppState.h"
#include "iv/logcat/ui/FieldDropDown.h"
#include "iv/logcat/ui/LogPainter.h"
#include "iv/logcat/ui/QuickFilterBar.h"
#include "iv/logcat/ui/RowTable.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"

namespace iv::logcat {

// All that the widget keeps from frame to frame. None of it is app state.
struct LogcatWidgetMemory {
  QuickFilterMemory quick;
  SuggestMemory suggest;
  RowTableMemory log;
  // Who paints rows, or null. It must outlive the view.
  LogPainter* painter = nullptr;
  // Who suggests values for the quick filter, or null. It must outlive the
  // view.
  FieldSuggester* suggester = nullptr;
};

// What the loop must do after a frame.
struct LogcatWidgetResult {
  // Something is moving by itself: draw again at once.
  bool animating = false;
  // Draw again after this many seconds even if nothing happens.
  std::optional<double> redrawAfter;
  // The user asked for the full logcat view: with Full view, or with the chip
  // of the filters, which also asks for the filter list.
  bool fullViewPressed = false;
  bool filtersPressed = false;
};

// The log as a widget of a larger window: one toolbar row (Start, Stop or
// Retry, Full view, New window, a chip when filters of the list are on, and
// the quick filter), the log with a right-click menu of Copy only, and the
// status line. It fills the Dear ImGui child area that the caller has opened,
// and does not place itself. It does not change the filter list, which the
// full view makes. It reads the state and sends the messages that AppView
// does.
class LogcatWidgetView {
 public:
  static LogcatWidgetResult draw(const AppState& i_state,
                                 const ui::Look& i_look,
                                 LogcatWidgetMemory& o_memory,
                                 const mvu::Dispatch<AppMsg>& i_dispatch);
};

}  // namespace iv::logcat
