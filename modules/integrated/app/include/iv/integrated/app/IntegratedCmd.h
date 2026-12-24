#pragma once

#include <string>
#include <variant>

#include "iv/integrated/app/IntegratedState.h"

namespace iv::integrated {

// Stop these widgets, which the app does through their links.
struct StopWidgets {
  WidgetSet which;
};

// Try again to reach the devices.
struct RetryDevices {};

// Keep the theme that the user picked, by its name, between runs.
struct KeepTheme {
  std::string name;
};

using IntegratedCmd = std::variant<StopWidgets, RetryDevices, KeepTheme>;

}  // namespace iv::integrated
