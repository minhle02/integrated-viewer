#pragma once

#include <string_view>

#include "iv/ui/Look.h"

namespace iv::ui {

// The thin bar across the bottom that says what is going on. Its content goes
// between begin() and end(), each item after the first following
// ImGui::SameLine().
class StatusBar {
 public:
  static void begin(const char* const i_id, const Look& i_look);
  // i_wrong draws it as something that has gone wrong.
  static void text(const std::string_view i_text, const Look& i_look,
                   const bool i_wrong = false);
  static void end();
};

}  // namespace iv::ui
