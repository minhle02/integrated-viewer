#pragma once

#include <array>
#include <cstdint>

#include "iv/terminal/core/Cell.h"

namespace iv::terminal {

struct Rgb {
  uint8_t red = 0U;
  uint8_t green = 0U;
  uint8_t blue = 0U;

  bool operator==(const Rgb&) const = default;
};

// The colors that a theme gives the terminal: the 16 colors of the screen, and
// the colors of text that asked for none.
struct AnsiColors {
  std::array<Rgb, 16> ansi;
  Rgb foreground;
  Rgb background;
};

// Turns the colors that a program asked for into pixels. The first 16 colors
// are the theme's. The other 240 are those of xterm: a cube of 6 by 6 by 6, and
// 24 greys.
class Palette {
 public:
  static Rgb resolve(const TermColor& i_color, const AnsiColors& i_theme,
                     const bool i_foreground);

  static Rgb indexed(const uint8_t i_index, const AnsiColors& i_theme);
};

}  // namespace iv::terminal
