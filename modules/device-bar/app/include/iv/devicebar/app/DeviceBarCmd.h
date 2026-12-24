#pragma once

#include <optional>
#include <string>
#include <variant>

#include "iv/devicebar/app/DeviceBarState.h"

namespace iv::devicebar {

// Stop the features of these links, which the app does through the links.
struct StopLinks {
  LinkSet which;
};

// Try again to reach the devices.
struct RetryDevices {};

// Keep the theme that the user picked, by its name, between runs. Empty: keep
// none, so the next run follows the system.
struct KeepTheme {
  std::optional<std::string> name;
};

using DeviceBarCmd = std::variant<StopLinks, RetryDevices, KeepTheme>;

}  // namespace iv::devicebar
