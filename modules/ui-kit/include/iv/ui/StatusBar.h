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
  // Words in a color that means something, such as a warning.
  static void marked(const std::string_view i_text, const MarkColor i_mark,
                     const Look& i_look);
  // A small square of that color, before the words it is about, which follow it
  // on the same line.
  static void dot(const MarkColor i_mark, const Look& i_look);
  static void end();
};

}  // namespace iv::ui
