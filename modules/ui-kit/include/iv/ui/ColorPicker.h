#pragma once

#include <optional>

#include "iv/ui/Look.h"
#include "iv/ui/UserColor.h"

namespace iv::ui {

struct ColorPickerSpec {
  const char* id = "colors";
  // Nothing chosen, as for a filter that gives no color.
  std::optional<UserColor> chosen = {};
};

// The user colors, to choose a filter's or a group's: the 8 true colors in a
// row, then the button "More colors", whose menu has all 40. A ring marks the
// chosen one. When it is not a true color, the button shows a square of it.
// Dear ImGui keeps whether the menu is open.
class ColorPicker {
 public:
  // How wide draw() is, to lay out a row.
  static float width(const Look& i_look);

  // The color clicked, in the row or in the menu, if one was.
  static std::optional<UserColor> draw(const ColorPickerSpec& i_spec,
                                       const Look& i_look);
};

}  // namespace iv::ui
