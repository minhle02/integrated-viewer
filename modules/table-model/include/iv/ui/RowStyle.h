#pragma once

// How a row of a table is colored and marked, as data. No drawing: an app
// layer decides it, and whoever draws turns it into colors.

#include <cstdint>
#include <optional>

#include "iv/ui/MarkColor.h"
#include "iv/ui/UserColor.h"

namespace iv::ui {

// How a row is colored.
struct RowStyle {
  // The level's color, in the main columns. Without it the text has the
  // usual color. A look takes its place.
  std::optional<MarkColor> mark;
  // A filter's look. It takes the whole row, in every column.
  std::optional<UserLook> look;
  // A row of little importance, drawn dim. A look or a mark takes its place.
  bool dim = false;
  // A row apart from the others, drawn fainter than dim in every column. A
  // look or a mark takes its place.
  bool faint = false;
};

// A part of a cell's text, in bytes, from the start of a character to the end
// of one.
struct TextSpan {
  uint32_t offset = 0U;
  uint32_t length = 0U;
};

// A part of a cell's text in a look of its own, such as one that a plugin
// gives. It takes the place of every other color of those characters.
struct TextPaint {
  TextSpan span;
  UserLook look;
};

}  // namespace iv::ui
