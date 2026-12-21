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

// What the device bar shows and decides by.
struct IntegratedState {
  std::vector<ports::Device> devices;
  std::optional<base::Error> devicesError;  // why they cannot be known
  std::optional<std::string> chosen;        // what the device bar shows
  std::optional<std::string> pending;       // the dialog is open for it
  WidgetSet active;                         // as the app last told it
};

}  // namespace iv::integrated
