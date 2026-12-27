#pragma once

#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include "iv/options/OptionCatalog.h"

namespace iv::apps {

// The Appearance part of the settings page: the theme. It reads and writes the
// theme of the menu bar's state, so the menu bar and the page always agree, and
// the menu bar keeps it between runs.
class AppearancePart {
 public:
  static constexpr std::string_view ID = "appearance";
  static constexpr std::string_view THEME_KEY = "theme";
  // The value of the theme that follows the system.
  static constexpr std::string_view SYSTEM = "system";

  // i_theme gives the name of the theme now, as the menu bar's state has it:
  // none follows the system. i_pick picks one, as the theme drop-down of the
  // menu bar does: none follows the system.
  static options::OptionPart make(
      const std::function<std::optional<std::string>()>& i_theme,
      const std::function<void(std::optional<std::string>)>& i_pick);
};

}  // namespace iv::apps
