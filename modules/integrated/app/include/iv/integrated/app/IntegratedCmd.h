#pragma once

#include <variant>

#include "iv/integrated/app/IntegratedState.h"

namespace iv::integrated {

// Stop these widgets, which the app does through their links.
struct StopWidgets {
  WidgetSet which = {};
};

// Keep the layout between runs.
struct KeepLayout {
  Layout layout = LAYOUT_MIRROR_TERMINAL_LOGCAT;
};

using IntegratedCmd = std::variant<StopWidgets, KeepLayout>;

}  // namespace iv::integrated
