#pragma once

#include <optional>

#include "iv/ui/Look.h"
#include "iv/ui/Tokens.h"

namespace iv::ui {

struct ThemeDropdownSpec {
  const char* id = "theme";
  ThemeId shown = THEME_ID_GRAPHITE_DARK;
  // The app follows the system: the shown row has the chip "system".
  bool followsSystem = false;
};

// The drop-down of the theme ids, by theme, dark before light, with a line
// between the themes. The button shows the theme in use.
class ThemeDropdown {
 public:
  static constexpr float WIDTH = 170.0F;
  // The theme id clicked, which closes the list.
  static std::optional<ThemeId> draw(const ThemeDropdownSpec& i_spec,
                                     const Look& i_look);
};

}  // namespace iv::ui
