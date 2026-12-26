#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <cstdlib>

#include "iv/ui/UserPalette.h"

namespace iv::ui {
namespace {

constexpr std::array<Rgb, USER_HUE_MAX> TRUE_COLORS = {
    0xff0000U, 0xff8000U, 0xffff00U, 0x00ff00U,
    0x00ffffU, 0x0000ffU, 0x8000ffU, 0xff00ffU};

// How much white (above 0) or black (below 0) each shade mixes in.
constexpr std::array<double, USER_SHADE_MAX> MIX = {0.6, 0.3, 0.0, -0.3, -0.55};

uint32_t channel(const Rgb i_color, const uint32_t i_shift) {
  return (i_color >> i_shift) & 0xffU;
}

double lightness(const Rgb i_color) {
  return static_cast<double>(channel(i_color, 16U) + channel(i_color, 8U) +
                             channel(i_color, 0U));
}

TEST_CASE("The true row is the true colors, unchanged") {
  for (uint8_t hue = 0U; hue < USER_HUE_MAX; ++hue) {
    REQUIRE(UserPalette::rgb({static_cast<UserHue>(hue), USER_SHADE_TRUE}) ==
            TRUE_COLORS[hue]);
  }
}

TEST_CASE("Each shade is its true color mixed with white or black") {
  for (uint8_t shade = 0U; shade < USER_SHADE_MAX; ++shade) {
    for (uint8_t hue = 0U; hue < USER_HUE_MAX; ++hue) {
      const Rgb color = UserPalette::rgb(
          {static_cast<UserHue>(hue), static_cast<UserShade>(shade)});
      for (const uint32_t shift : {16U, 8U, 0U}) {
        const double pure = channel(TRUE_COLORS[hue], shift);
        const double mix = MIX[shade];
        const double wanted =
            mix >= 0.0 ? pure + (255.0 - pure) * mix : pure * (1.0 + mix);
        INFO("hue " << +hue << " shade " << +shade << " shift " << shift);
        REQUIRE(std::abs(static_cast<double>(channel(color, shift)) - wanted) <=
                1.0);
      }
    }
  }
}

TEST_CASE("Each hue goes from light to dark") {
  for (uint8_t hue = 0U; hue < USER_HUE_MAX; ++hue) {
    for (uint8_t shade = 1U; shade < USER_SHADE_MAX; ++shade) {
      const auto at = [hue](const uint8_t i_shade) {
        return lightness(UserPalette::rgb(
            {static_cast<UserHue>(hue), static_cast<UserShade>(i_shade)}));
      };
      REQUIRE(at(shade) < at(static_cast<uint8_t>(shade - 1U)));
    }
  }
}

TEST_CASE("Text in the ink is readable on every user color") {
  for (uint8_t shade = 0U; shade < USER_SHADE_MAX; ++shade) {
    for (uint8_t hue = 0U; hue < USER_HUE_MAX; ++hue) {
      const UserColor color{static_cast<UserHue>(hue),
                            static_cast<UserShade>(shade)};
      const Rgb ink = UserPalette::ink(color);
      REQUIRE((ink == 0x000000U || ink == 0xffffffU));
      REQUIRE(UserPalette::contrast(ink, UserPalette::rgb(color)) >= 4.5);
    }
  }
}

TEST_CASE("A user color has a label") {
  REQUIRE(UserPalette::label({USER_HUE_BLUE, USER_SHADE_TRUE}) == "Blue");
  REQUIRE(UserPalette::label({USER_HUE_BLUE, USER_SHADE_LIGHTER}) ==
          "Blue lighter");
  REQUIRE(UserPalette::hueLabel(USER_HUE_MAGENTA) == "Magenta");
  REQUIRE(UserPalette::shadeLabel(USER_SHADE_DARKEST) == "darkest");
  REQUIRE(UserPalette::shadeLabel(USER_SHADE_TRUE).empty());
}

}  // namespace
}  // namespace iv::ui
