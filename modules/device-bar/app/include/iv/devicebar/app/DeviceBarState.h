#pragma once

#include <bitset>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "iv/base/Error.h"
#include "iv/ports/DeviceService.h"

namespace iv::devicebar {

// The most links that an app can give the device bar.
constexpr size_t MAX_LINKS = 8U;

// A set of links, such as those whose feature is active: one bit for each
// link, in the order that the app gives them.
using LinkSet = std::bitset<MAX_LINKS>;

// What the device bar shows and decides by: the devices, the chosen one, the
// one that the dialog asks about, and the theme.
struct DeviceBarState {
  std::vector<ports::Device> devices;
  std::optional<base::Error> devicesError;  // why they cannot be known
  std::optional<std::string> chosen;        // what the device bar shows
  std::optional<std::string> pending;       // the dialog is open for it
  LinkSet active;                           // as the app last told it
  // The name of the theme that the user picked, such as "stone-light", as the
  // settings keep it. Empty: the window follows the system.
  std::optional<std::string> theme;
};

}  // namespace iv::devicebar
