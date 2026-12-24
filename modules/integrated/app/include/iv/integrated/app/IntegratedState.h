#pragma once

#include <bitset>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "iv/base/Error.h"
#include "iv/ports/DeviceService.h"

namespace iv::integrated {

// The three widgets of the window, in the order of the apps' links.
enum Widget : uint8_t {
  WIDGET_SCRCPY = 0,
  WIDGET_TERMINAL,
  WIDGET_LOGCAT,
  WIDGET_MAX,
};

// A set of widgets, such as those that are active.
using WidgetSet = std::bitset<WIDGET_MAX>;

// The pages of the window, in the order of the rail. The shell knows them by
// number only: the app says what each draws.
enum Page : uint8_t {
  PAGE_INTEGRATED = 0,  // the three widgets
  PAGE_LOGCAT,          // the full logcat viewer
  PAGE_MAX,
};

// What the shell shows and decides by: the page, the theme, and the device
// bar.
struct IntegratedState {
  Page page = PAGE_INTEGRATED;
  // The name of the theme that the user picked, such as "stone-light", as the
  // settings keep it. Empty: the window follows the system.
  std::optional<std::string> theme;
  std::vector<ports::Device> devices;
  std::optional<base::Error> devicesError;  // why they cannot be known
  std::optional<std::string> chosen;        // what the device bar shows
  std::optional<std::string> pending;       // the dialog is open for it
  WidgetSet active;                         // as the app last told it
};

}  // namespace iv::integrated
