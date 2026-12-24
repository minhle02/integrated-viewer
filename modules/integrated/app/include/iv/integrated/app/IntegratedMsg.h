#pragma once

#include <optional>
#include <string>
#include <variant>

#include "iv/integrated/app/IntegratedState.h"
#include "iv/ports/DeviceService.h"

namespace iv::integrated {

// From the view.
struct DevicePicked {
  std::string serial;
};
struct ChangeConfirmed {};
struct ChangeCancelled {};
// Try again to reach the devices, for all three widgets.
struct DevicesRetryPressed {};
// From the rail, its keys, or a widget that asks for a page.
struct PagePicked {
  Page page = PAGE_INTEGRATED;
};

// From the theme drop-down of the device bar: the name of the theme. Empty:
// System, so the theme follows the system again.
struct ThemePicked {
  std::optional<std::string> name;
};

// From the source.
struct DevicesChanged {
  ports::DeviceSnapshot snapshot;
};

// From the app, when the set of active widgets changes.
struct WidgetsChanged {
  WidgetSet active;
};

using IntegratedMsg =
    std::variant<DevicePicked, ChangeConfirmed, ChangeCancelled,
                 DevicesRetryPressed, PagePicked, ThemePicked, DevicesChanged,
                 WidgetsChanged>;

}  // namespace iv::integrated
