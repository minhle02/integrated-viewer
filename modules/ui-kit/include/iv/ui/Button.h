#pragma once

#include <cstdint>
#include <string_view>

#include "iv/ui/Look.h"

namespace iv::ui {

enum ButtonKind : uint8_t {
  BUTTON_KIND_NORMAL = 0,
  // The main action of its place, such as Apply.
  BUTTON_KIND_PRIMARY,
  BUTTON_KIND_MAX,
};

struct ButtonSpec {
  // Names the button among its neighbours.
  const char* id = "button";
  // Either may be empty. An icon alone makes a square button.
  std::string_view icon = {};
  std::string_view label = {};
  ButtonKind kind = BUTTON_KIND_NORMAL;
  bool disabled = false;
  std::string_view tooltip = {};
  // 0 fits what it says. A button whose words change keeps its place with one.
  float width = 0.0F;
};

class Button {
 public:
  // Whether it was clicked.
  static bool draw(const ButtonSpec& i_spec, const Look& i_look);
};

}  // namespace iv::ui
