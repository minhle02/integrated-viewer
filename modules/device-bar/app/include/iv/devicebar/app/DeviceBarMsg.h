#pragma once

#include <optional>
#include <string>
#include <variant>

#include "iv/devicebar/app/DeviceBarState.h"
#include "iv/ports/DeviceService.h"

namespace iv::devicebar {

// From the view.
struct DevicePicked {
  std::string serial;
};
struct ChangeConfirmed {};
struct ChangeCancelled {};
// Try again to reach the devices, for all the features.
struct DevicesRetryPressed {};

// From the theme drop-down of the device bar: the name of the theme. Empty:
// System, so the theme follows the system again.
struct ThemePicked {
  std::optional<std::string> name;
};

// From the source.
struct DevicesChanged {
  ports::DeviceSnapshot snapshot;
};

// From the app, when the set of active links changes.
struct LinksChanged {
  LinkSet active;
};

using DeviceBarMsg = std::variant<DevicePicked, ChangeConfirmed,
                                  ChangeCancelled, DevicesRetryPressed,
                                  ThemePicked, DevicesChanged, LinksChanged>;

}  // namespace iv::devicebar
