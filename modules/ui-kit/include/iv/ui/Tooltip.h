#pragma once

#include <string_view>

namespace iv::ui {

class Tooltip {
 public:
  // Shows the text once the mouse has rested on the item drawn last. Nothing
  // for empty text.
  static void show(const std::string_view i_text);
};

}  // namespace iv::ui
