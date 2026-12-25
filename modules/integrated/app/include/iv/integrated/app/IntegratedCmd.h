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

// Keep the alignment of the mirror between runs.
struct KeepAlign {
  Mirror mirror = MIRROR_FIRST;
  PictureAlign align = PICTURE_ALIGN_CENTER;
};

using IntegratedCmd = std::variant<StopWidgets, KeepLayout, KeepAlign>;

}  // namespace iv::integrated
