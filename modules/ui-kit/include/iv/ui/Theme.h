#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "iv/ui/Tokens.h"

namespace iv::ui {

// The themes: the tokens' values and the corners of each theme id.
class Theme {
 public:
  static const Palette& palette(const ThemeId i_id);
  static Color color(const ThemeId i_id, const ColorToken i_token);
  static Color mark(const ThemeId i_id, const MarkColor i_mark);
  // The id whose palette has this name, such as "stone-light".
  static std::optional<ThemeId> find(const std::string_view i_name);
  // The theme of the first start: Graphite, in the form of the system.
  static ThemeId forSystem(const bool i_systemPrefersDark);
  // The color, opaque, as Dear ImGui's draw lists and style stack take it.
  static uint32_t packed(const Color i_color);
  // Gives Dear ImGui's own style the theme's colors and sizes, so that what it
  // draws by itself matches. Needs a Dear ImGui context.
  static void apply(const ThemeId i_id);
};

}  // namespace iv::ui
