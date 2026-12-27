#pragma once

#include <string_view>

#include "iv/ui/Look.h"

namespace iv::ui {

struct ChipSpec {
  std::string_view text = {};
  // Something is wrong: the text and the border are red, with no highlight.
  bool wrong = false;
};

// A short state in a rounded frame, such as "Remote ADB On". It takes no input.
class Chip {
 public:
  // At the cursor, in the middle of a row of a control's height.
  static void draw(const ChipSpec& i_spec, const Look& i_look);

  static float width(const ChipSpec& i_spec, const Look& i_look);
};

}  // namespace iv::ui
