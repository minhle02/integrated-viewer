#pragma once

#include <optional>
#include <string_view>

#include "iv/ui/Look.h"

namespace iv::ui {

struct ToggleButtonSpec {
  const char* id = "toggle";
  std::string_view label = {};
  bool on = false;
  // Colors the label while on, such as a log level's.
  std::optional<MarkColor> mark = {};
  std::string_view tooltip = {};
  bool disabled = false;
};

// A button that stays pressed: a level, or matching case.
class ToggleButton {
 public:
  // Whether it was clicked, and so is to be switched.
  static bool draw(const ToggleButtonSpec& i_spec, const Look& i_look);
};

}  // namespace iv::ui
