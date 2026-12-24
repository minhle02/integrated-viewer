#include "iv/ui/UserPalette.h"

#include <algorithm>
#include <cmath>

namespace iv::ui {
namespace {

constexpr Rgb BLACK = 0x000000U;
constexpr Rgb WHITE = 0xffffffU;

constexpr std::array<std::string_view, USER_HUE_MAX> HUE_LABELS = {
    "Red", "Orange", "Yellow", "Green", "Cyan", "Blue", "Purple", "Magenta"};

constexpr std::array<std::string_view, USER_SHADE_MAX> SHADE_LABELS = {
    "lightest", "lighter", "", "darker", "darkest"};

double luminance(const Rgb i_color) {
  const auto linear = [](const Rgb i_channel) {
    const double value = static_cast<double>(i_channel & 0xffU) / 255.0;
    return value <= 0.04045 ? value / 12.92
                            : std::pow((value + 0.055) / 1.055, 2.4);
  };
  return 0.2126 * linear(i_color >> 16U) + 0.7152 * linear(i_color >> 8U) +
         0.0722 * linear(i_color);
}

size_t indexOf(const UserColor i_color) {
  return static_cast<size_t>(i_color.shade) * USER_HUE_MAX + i_color.hue;
}

// Worked out once, as the table is fixed.
std::array<Rgb, USER_COLORS.size()> inks() {
  std::array<Rgb, USER_COLORS.size()> out{};
  for (size_t index = 0U; index < USER_COLORS.size(); ++index) {
    const Rgb color = USER_COLORS[index];
    out[index] = UserPalette::contrast(BLACK, color) >=
                         UserPalette::contrast(WHITE, color)
                     ? BLACK
                     : WHITE;
  }
  return out;
}

}  // namespace

Rgb UserPalette::rgb(const UserColor i_color) {
  return USER_COLORS[indexOf(i_color)];
}

Rgb UserPalette::ink(const UserColor i_color) {
  static const std::array<Rgb, USER_COLORS.size()> table = inks();
  return table[indexOf(i_color)];
}

std::string UserPalette::label(const UserColor i_color) {
  std::string text(HUE_LABELS[i_color.hue]);
  if (i_color.shade != USER_SHADE_TRUE) {
    text += ' ';
    text += SHADE_LABELS[i_color.shade];
  }
  return text;
}

std::string_view UserPalette::hueLabel(const UserHue i_hue) {
  return HUE_LABELS[i_hue];
}

std::string_view UserPalette::shadeLabel(const UserShade i_shade) {
  return SHADE_LABELS[i_shade];
}

double UserPalette::contrast(const Rgb i_first, const Rgb i_second) {
  // From a list, which gives copies rather than references to temporaries.
  const auto [low, high] =
      std::minmax({luminance(i_first), luminance(i_second)});
  return (high + 0.05) / (low + 0.05);
}

}  // namespace iv::ui
