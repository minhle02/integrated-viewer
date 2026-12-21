#pragma once

#include <variant>

#include "iv/integrated/app/IntegratedState.h"

namespace iv::integrated {

// Stop these widgets, which the app does through their links.
struct StopWidgets {
  WidgetSet which;
};

// Try again to reach the devices.
struct RetryDevices {};

using IntegratedCmd = std::variant<StopWidgets, RetryDevices>;

}  // namespace iv::integrated
