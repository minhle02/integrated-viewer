#include "iv/terminal/core/Palette.h"

#include <array>

namespace iv::terminal {
namespace {

constexpr uint8_t CUBE_START = 16U;
constexpr uint8_t GREY_START = 232U;
constexpr uint8_t CUBE_SIDE = 6U;
constexpr std::array<uint8_t, CUBE_SIDE> CUBE_LEVELS = {0U,   95U,  135U,
                                                        175U, 215U, 255U};
constexpr uint8_t GREY_FIRST = 8U;
constexpr uint8_t GREY_STEP = 10U;

}  // namespace

Rgb Palette::indexed(const uint8_t i_index, const AnsiColors& i_theme) {
  if (i_index < CUBE_START) {
    return i_theme.ansi[i_index];
  }
  if (i_index < GREY_START) {
    const uint8_t cube = i_index - CUBE_START;
    return {CUBE_LEVELS[cube / (CUBE_SIDE * CUBE_SIDE)],
            CUBE_LEVELS[(cube / CUBE_SIDE) % CUBE_SIDE],
            CUBE_LEVELS[cube % CUBE_SIDE]};
  }
  const auto grey =
      static_cast<uint8_t>(GREY_FIRST + GREY_STEP * (i_index - GREY_START));
  return {grey, grey, grey};
}

Rgb Palette::resolve(const TermColor& i_color, const AnsiColors& i_theme,
                     const bool i_foreground) {
  switch (i_color.kind) {
    case COLOR_KIND_INDEXED:
      return indexed(i_color.index, i_theme);
    case COLOR_KIND_RGB:
      return {i_color.red, i_color.green, i_color.blue};
    default:
      return i_foreground ? i_theme.foreground : i_theme.background;
  }
}

}  // namespace iv::terminal
