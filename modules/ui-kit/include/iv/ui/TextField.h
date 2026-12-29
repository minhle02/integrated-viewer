#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include "iv/ui/Look.h"

namespace iv::ui {

// A text for a field to take, and where the cursor goes in it, in bytes.
struct TextFieldEdit {
  std::string_view text;
  size_t cursor = 0U;
};

struct TextFieldSpec {
  const char* id = "field";
  std::string_view value = {};
  // Shown while the field is empty.
  std::string_view hint = {};
  // If not empty, the field is marked wrong and this is shown under it.
  std::string_view error = {};
  // Marked wrong without words under it, where there is no room for them.
  bool wrong = false;
  // In logical units. 0 takes the width there is.
  float width = 0.0F;
  // In the log's font, as for a pattern.
  bool monospace = false;
  // More than 0 makes a field of more than one line, this high. Enter then
  // adds a line, and does not end the field.
  float height = 0.0F;
  // Takes the keyboard in this frame, with its text selected, so that typing
  // replaces it. Set it for one frame, when the user asks to go to the field.
  bool focus = false;
  // Takes this text, and the keyboard if it does not have it, with nothing
  // selected. Set it for one frame. A text that is not the value is reported as
  // changed. For a field of one line.
  std::optional<TextFieldEdit> edit = {};
};

struct TextFieldResult {
  // The text after typing, if it is no longer the value given.
  std::optional<std::string> changed;
  // Enter was pressed in the field.
  bool entered = false;
  // The field got the keyboard in this frame.
  bool activated = false;
  // The field lost the keyboard in this frame: Enter, Escape, the Tab key, or a
  // press of the mouse outside it. Enter sets this and entered both.
  bool left = false;
  // The field has the keyboard, and its cursor, in bytes from the start.
  bool active = false;
  size_t cursor = 0U;
};

class TextField {
 public:
  static TextFieldResult draw(const TextFieldSpec& i_spec, const Look& i_look);
};

}  // namespace iv::ui
