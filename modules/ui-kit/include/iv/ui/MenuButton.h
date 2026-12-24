#pragma once

#include <functional>
#include <string_view>

#include "iv/ui/Look.h"

namespace iv::ui {

struct MenuButtonSpec {
  // Names the button among its neighbours.
  const char* id = "menu";
  std::string_view label = {};
  bool disabled = false;
  // Shown when the mouse rests on it, also while it is off.
  std::string_view tooltip = {};
};

// A flat button with a chevron, as the menu of a bar has it. A click opens a
// panel under it, by its right edge, in the colors of a popup. A click outside
// the panel, or Escape, closes it. Call it every frame from the same place.
class MenuButton {
 public:
  // The width of the button.
  static float width(const MenuButtonSpec& i_spec, const Look& i_look);

  // i_content draws what is in the panel, in each frame while it is open.
  // When it returns true, the panel closes. Whether the panel is open after
  // this frame.
  static bool draw(const MenuButtonSpec& i_spec, const Look& i_look,
                   const std::function<bool()>& i_content);
};

}  // namespace iv::ui
