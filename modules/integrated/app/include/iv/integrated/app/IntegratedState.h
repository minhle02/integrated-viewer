#pragma once

#include <cstdint>

namespace iv::integrated {

// The three widgets of the window, in the order of the apps' links to the
// device bar.
enum Widget : uint8_t {
  WIDGET_SCRCPY = 0,
  WIDGET_TERMINAL,
  WIDGET_LOGCAT,
  WIDGET_MAX,
};

// The pages of the window, in the order of the rail. The shell knows them by
// number only: the app says what each draws.
enum Page : uint8_t {
  PAGE_INTEGRATED = 0,  // the three widgets
  PAGE_LOGCAT,          // the full logcat viewer
  PAGE_MAX,
};

// What the shell shows: the page. The device bar has a state of its own.
struct IntegratedState {
  Page page = PAGE_INTEGRATED;
};

}  // namespace iv::integrated
