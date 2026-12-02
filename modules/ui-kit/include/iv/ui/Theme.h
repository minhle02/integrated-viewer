#pragma once

#include <cstdint>

#include "iv/ui/Tokens.h"

namespace iv::ui {

// The tokens' values in a theme.
class Theme {
 public:
  static Color color(const ThemeMode i_mode, const ColorToken i_token);
  static Color mark(const ThemeMode i_mode, const MarkColor i_mark);

  // The color, opaque, as Dear ImGui's draw lists and style stack take it.
  static uint32_t packed(const Color i_color);

  // Gives Dear ImGui's own style the theme's colors and sizes, so that what it
  // draws by itself matches. Needs a Dear ImGui context.
  static void apply(const ThemeMode i_mode);
};

}  // namespace iv::ui
