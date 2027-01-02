#pragma once

#include <string_view>

#include "iv/ui/Look.h"

namespace iv::ui {

struct DropSignSpec {
  // The area that accepts the drop, in the units of the window.
  float left = 0.0F;
  float top = 0.0F;
  float right = 0.0F;
  float bottom = 0.0F;
  std::string_view text = {};
  // The mouse is over the area: a drop now is accepted.
  bool over = false;
};

// The sign over an area while the user drags something from outside that can be
// dropped there. It takes no input.
class DropSign {
 public:
  // Outside any window of Dear ImGui, after those that it covers.
  static void draw(const DropSignSpec& i_spec, const Look& i_look);
};

}  // namespace iv::ui
