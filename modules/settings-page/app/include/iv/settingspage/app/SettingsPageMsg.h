#pragma once

#include <string>
#include <variant>

#include "iv/options/OptionCatalog.h"
#include "iv/options/OptionSpec.h"
#include "iv/settingspage/app/SettingsPageState.h"

namespace iv::settingspage {

// The text of the search field changed.
struct SearchEdited {
  std::string text;
};

// The user ended an edit of an option: the text of its field, or the value of
// its check box or drop-down, as text. The spec is the one that the page
// showed: the update checks the text with it.
struct OptionEdited {
  options::OptionId option;
  options::OptionSpec spec;
  std::string text;
};

// Reset was pressed: the option goes back to its default.
struct OptionReset {
  options::OptionId option;
};

// The app could not keep a value that fit: the field stays red, with why.
struct OptionRefused {
  options::OptionId option;
  RefusedText refused;
};

// The switch of a plugin.
struct PluginSwitched {
  std::string name;
  bool off = false;
};

// Reload was pressed.
struct PluginsReloaded {};

// Log or Hide log was pressed on the row of a plugin.
struct LogToggled {
  std::string name;
};

using SettingsPageMsg =
    std::variant<SearchEdited, OptionEdited, OptionReset, OptionRefused,
                 PluginSwitched, PluginsReloaded, LogToggled>;

}  // namespace iv::settingspage
