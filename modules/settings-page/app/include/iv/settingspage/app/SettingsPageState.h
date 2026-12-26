#pragma once

#include <map>
#include <optional>
#include <string>

#include "iv/options/OptionCatalog.h"

namespace iv::settingspage {

// A field whose text did not fit its option: the text stays, with the reason.
struct RefusedText {
  std::string text;    // as the user typed it
  std::string reason;  // shown under the field

  bool operator==(const RefusedText&) const = default;
};

// What the settings page holds. The options and the plugins are the app's: the
// view gets them in each frame.
struct SettingsPageState {
  // The text of the search field. Empty: all options show.
  std::string search;
  // The name of the plugin whose log is open, if one is.
  std::optional<std::string> logOpen;
  // The fields that are red.
  std::map<options::OptionId, RefusedText> refused;
};

}  // namespace iv::settingspage
