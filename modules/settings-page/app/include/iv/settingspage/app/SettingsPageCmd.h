#pragma once

#include <string>
#include <variant>

#include "iv/options/OptionCatalog.h"
#include "iv/options/OptionSpec.h"

namespace iv::settingspage {

// Keep a value that fits the option. If the app cannot, it answers with
// OptionRefused, with the text.
struct WriteOption {
  options::OptionId option;
  options::OptionValue value;
  std::string text;  // as the user typed it

  bool operator==(const WriteOption&) const = default;
};

// The option goes back to its default.
struct ResetOption {
  options::OptionId option;

  bool operator==(const ResetOption&) const = default;
};

// Turn a plugin off or on, and keep that.
struct SwitchPlugin {
  std::string name;
  bool off = false;

  bool operator==(const SwitchPlugin&) const = default;
};

// Load all the plugins again.
struct ReloadPlugins {
  bool operator==(const ReloadPlugins&) const = default;
};

using SettingsPageCmd =
    std::variant<WriteOption, ResetOption, SwitchPlugin, ReloadPlugins>;

}  // namespace iv::settingspage
