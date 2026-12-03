#pragma once

#include "iv/ui/Look.h"

namespace iv::ui {

// The bar of actions across the top. Put controls between begin() and end(),
// each after the first following ImGui::SameLine().
class Toolbar {
 public:
  static void begin(const char* const i_id, const Look& i_look);
  // A line between groups of controls, after one and before the next.
  static void divider(const Look& i_look);
  static void end();
};

}  // namespace iv::ui
