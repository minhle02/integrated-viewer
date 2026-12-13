#pragma once

// How a row of a table is colored and marked, as data. No drawing: an app
// layer decides it, and whoever draws turns it into colors.

#include <cstdint>
#include <optional>

namespace iv::ui {

// The colors a filter can give its rows. Errors are RED, warnings YELLOW and
// success GREEN.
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

// How a row is colored.
struct RowStyle {
  // Colors the row. Without it the text has the usual color.
  std::optional<MarkColor> mark;
  // The mark colors the secondary columns too, as a filter's does.
  bool wholeRow = false;
  // A row of little importance, drawn dim. A mark takes its place.
  bool dim = false;
  // A row apart from the others, drawn fainter than dim in every column. A
  // mark takes its place.
  bool faint = false;
};

// A part of a cell's text, in bytes, from the start of a character to the end
// of one.
struct TextSpan {
  uint32_t offset = 0U;
  uint32_t length = 0U;
};

}  // namespace iv::ui
