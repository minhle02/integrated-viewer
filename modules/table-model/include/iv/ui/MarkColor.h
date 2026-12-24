#pragma once

#include <cstdint>

namespace iv::ui {

// The marks of the theme: colors with a meaning, such as a level. Errors are
// RED, warnings YELLOW and success GREEN. A filter's color is a UserLook.
enum MarkColor : uint8_t {
  MARK_COLOR_RED = 0,
  MARK_COLOR_ORANGE,
  MARK_COLOR_YELLOW,
  MARK_COLOR_OLIVE,
  MARK_COLOR_GREEN,
  MARK_COLOR_TEAL,
  MARK_COLOR_BLUE,
  MARK_COLOR_VIOLET,
  MARK_COLOR_PINK,
  MARK_COLOR_BROWN,
  MARK_COLOR_MAX,
};

}  // namespace iv::ui
