#include <catch2/catch_test_macros.hpp>

#include "iv/terminal/core/Palette.h"

namespace iv::terminal {
namespace {

AnsiColors theme() {
  AnsiColors colors;
  for (uint8_t index = 0U; index < 16U; ++index) {
    colors.ansi[index] = {index, index, index};
  }
  colors.foreground = {200U, 200U, 200U};
  colors.background = {10U, 10U, 10U};
  return colors;
}

}  // namespace

TEST_CASE("Palette: the first 16 colors are the theme's") {
  CHECK(Palette::indexed(3U, theme()) == Rgb{3U, 3U, 3U});
  CHECK(Palette::indexed(15U, theme()) == Rgb{15U, 15U, 15U});
}

TEST_CASE("Palette: the cube and the greys are xterm's") {
  CHECK(Palette::indexed(16U, theme()) == Rgb{0U, 0U, 0U});
  CHECK(Palette::indexed(17U, theme()) == Rgb{0U, 0U, 95U});
  CHECK(Palette::indexed(196U, theme()) == Rgb{255U, 0U, 0U});
  CHECK(Palette::indexed(231U, theme()) == Rgb{255U, 255U, 255U});
  CHECK(Palette::indexed(232U, theme()) == Rgb{8U, 8U, 8U});
  CHECK(Palette::indexed(255U, theme()) == Rgb{238U, 238U, 238U});
}

TEST_CASE(
    "Palette: a color that asked for none is the theme's text or ground") {
  const TermColor none;
  CHECK(Palette::resolve(none, theme(), true) == Rgb{200U, 200U, 200U});
  CHECK(Palette::resolve(none, theme(), false) == Rgb{10U, 10U, 10U});
  const TermColor rgb{COLOR_KIND_RGB, 0U, 1U, 2U, 3U};
  CHECK(Palette::resolve(rgb, theme(), true) == Rgb{1U, 2U, 3U});
}

}  // namespace iv::terminal
