#pragma once

#include "iv/ui/Fonts.h"
#include "iv/ui/Tokens.h"

namespace iv::ui {

// What a component is drawn with: the theme and the loaded fonts.
struct Look {
  ThemeMode mode = THEME_MODE_DARK;
  FontSet fonts;
};

}  // namespace iv::ui
