#pragma once

#include <cstdint>

namespace iv::terminal {

enum ColorKind : uint8_t {
  COLOR_KIND_DEFAULT = 0,  // the text color, or the color behind the text
  COLOR_KIND_INDEXED,      // one of the 256 colors of xterm
  COLOR_KIND_RGB,
  COLOR_KIND_MAX,
};

// A color as the program on the device asked for it. A palette turns it into
// pixels.
struct TermColor {
  ColorKind kind = COLOR_KIND_DEFAULT;
  uint8_t index = 0U;  // with COLOR_KIND_INDEXED
  uint8_t red = 0U;    // with COLOR_KIND_RGB
  uint8_t green = 0U;
  uint8_t blue = 0U;

  bool operator==(const TermColor&) const = default;
};

struct Style {
  TermColor fg;
  TermColor bg;
  bool bold = false;
  bool italic = false;
  bool underline = false;
  bool reverse = false;
  bool strike = false;

  bool operator==(const Style&) const = default;
};

// One place on the screen.
struct Cell {
  char32_t ch = U' ';
  // 2 for the left half of a wide character, and 0 for its right half.
  uint8_t width = 1U;
  Style style;

  bool operator==(const Cell&) const = default;
};

struct CellSize {
  uint16_t cols = 80U;
  uint16_t rows = 24U;

  bool operator==(const CellSize&) const = default;
};

}  // namespace iv::terminal
