#pragma once

#include <cstdint>

#include "iv/ui/Look.h"

namespace iv::ui {

// The bar of actions across the top. Put controls between begin() and end(),
// each after the first following ImGui::SameLine(). With more than one row, put
// each group in an ImGui group, and the next row of it TOOLBAR_ROW_STEP below
// the first.
class Toolbar {
 public:
  // The bar is as high as its rows, with room above and below them.
  static void begin(const char* const i_id, const Look& i_look,
                    const uint32_t i_rows = 1U);
  // A line between groups of controls, after one and before the next, as high
  // as the rows.
  static void divider(const Look& i_look, const uint32_t i_rows = 1U);
  static void end();
};

}  // namespace iv::ui
