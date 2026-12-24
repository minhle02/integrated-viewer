#pragma once

#include <optional>
#include <string_view>

#include "iv/ui/Look.h"
#include "iv/ui/Tokens.h"

namespace iv::ui {

struct ThemeDropdownSpec {
  const char* id = "theme";
  ThemeId shown = THEME_ID_GRAPHITE_DARK;
  // The app follows the system: the System row is chosen, and the shown row
  // has the chip "system".
  bool followsSystem = false;
  // Before the name of the theme on the button, in a dim color, such as
  // "Theme:".
  std::string_view prefix = {};
};

// What the user picked in the list.
struct ThemePick {
  // Empty: the System row, so the app follows the system again.
  std::optional<ThemeId> theme;
};

// The drop-down of the themes: first System, in italic, then the theme ids by
// theme, dark before light, with a line between the themes. The button shows
// the theme in use.
class ThemeDropdown {
 public:
  static constexpr float WIDTH = 190.0F;
  // The row clicked, which closes the list.
  static std::optional<ThemePick> draw(const ThemeDropdownSpec& i_spec,
                                       const Look& i_look);
};

}  // namespace iv::ui
