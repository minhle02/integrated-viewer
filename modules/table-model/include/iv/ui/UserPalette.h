#pragma once

// The RGB values of the 40 user colors: the one place that has them. They are
// the same in every theme. The UI kit draws with them, and the client sends
// them to a TypeScript UI, which is built without the UI kit.

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

#include "iv/ui/UserColor.h"

namespace iv::ui {

// 0xRRGGBB.
using Rgb = uint32_t;

// Row by row, from lightest to darkest, in the order of the hues:
// index = shade * USER_HUE_MAX + hue. The true row is the pure colors. The
// rows above mix it with 60 % and 30 % white, the rows below with 30 % and
// 55 % black, each channel rounded half up.
inline constexpr std::array<Rgb, USER_COLOR_COUNT> USER_COLORS = {
    // lightest
    0xff9999U,
    0xffcc99U,
    0xffff99U,
    0x99ff99U,
    0x99ffffU,
    0x9999ffU,
    0xcc99ffU,
    0xff99ffU,
    // lighter
    0xff4d4dU,
    0xffa64dU,
    0xffff4dU,
    0x4dff4dU,
    0x4dffffU,
    0x4d4dffU,
    0xa64dffU,
    0xff4dffU,
    // true
    0xff0000U,
    0xff8000U,
    0xffff00U,
    0x00ff00U,
    0x00ffffU,
    0x0000ffU,
    0x8000ffU,
    0xff00ffU,
    // darker
    0xb30000U,
    0xb35a00U,
    0xb3b300U,
    0x00b300U,
    0x00b3b3U,
    0x0000b3U,
    0x5a00b3U,
    0xb300b3U,
    // darkest
    0x730000U,
    0x733a00U,
    0x737300U,
    0x007300U,
    0x007373U,
    0x000073U,
    0x3a0073U,
    0x730073U,
};

class UserPalette {
 public:
  static Rgb rgb(const UserColor i_color);
  // Black or white: the one with more contrast on rgb(i_color). Text in it
  // has a contrast of at least 4.5 on every user color.
  static Rgb ink(const UserColor i_color);
  // "Blue lighter", or "Blue" for a true color.
  static std::string label(const UserColor i_color);
  static std::string_view hueLabel(const UserHue i_hue);  // "Blue"
  // "lighter", or "" for the true shade.
  static std::string_view shadeLabel(const UserShade i_shade);
  // The contrast of two colors, as the web accessibility guidelines define
  // it: from 1 to 21. Text needs 4.5.
  static double contrast(const Rgb i_first, const Rgb i_second);
};

}  // namespace iv::ui
