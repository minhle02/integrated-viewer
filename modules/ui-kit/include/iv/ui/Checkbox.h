#pragma once

#include <string_view>

#include "iv/ui/Look.h"

namespace iv::ui {

struct CheckboxSpec {
  const char* id = "check";
  // May be empty, for a box alone.
  std::string_view label = {};
  bool checked = false;
};

class Checkbox {
 public:
  // Whether it was clicked, and so is to be switched.
  static bool draw(const CheckboxSpec& i_spec, const Look& i_look);
};

}  // namespace iv::ui
