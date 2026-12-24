#include <imgui.h>

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>

#include "iv/ui/Theme.h"

namespace iv::ui {
namespace {

// Contrast ratio of two colors, as the web accessibility guidelines define it.
// Text needs 4.5.
double contrast(const Color i_first, const Color i_second) {
  const auto luminance = [](const Color i_color) {
    const auto linear = [](const uint8_t i_channel) {
      const double value = i_channel / 255.0;
      return value <= 0.04045 ? value / 12.92
                              : std::pow((value + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * linear(i_color.red) + 0.7152 * linear(i_color.green) +
           0.0722 * linear(i_color.blue);
  };
  // From a list, which gives copies rather than references.
  const auto [low, high] =
      std::minmax({luminance(i_first), luminance(i_second)});
  return (high + 0.05) / (low + 0.05);
}

constexpr double READABLE = 4.5;

// Every theme id, for a loop.
std::array<ThemeId, THEME_ID_MAX> allThemes() {
  std::array<ThemeId, THEME_ID_MAX> ids{};
  for (uint8_t id = 0U; id < THEME_ID_MAX; ++id) {
    ids.at(id) = static_cast<ThemeId>(id);
  }
  return ids;
}

TEST_CASE("Text is readable on what is behind it, in every theme") {
  for (const ThemeId theme : allThemes()) {
    CAPTURE(Theme::palette(theme).name);
    const auto of = [theme](const ColorToken i_token) {
      return Theme::color(theme, i_token);
    };
    for (const ColorToken behind :
         {COLOR_TOKEN_TABLE, COLOR_TOKEN_PANEL, COLOR_TOKEN_BAR,
          COLOR_TOKEN_RAISED, COLOR_TOKEN_HOVER, COLOR_TOKEN_SELECTED}) {
      CAPTURE(behind);
      REQUIRE(contrast(of(COLOR_TOKEN_TEXT), of(behind)) >= READABLE);
      REQUIRE(contrast(of(COLOR_TOKEN_DIM), of(behind)) >= READABLE);
    }
    REQUIRE(contrast(of(COLOR_TOKEN_ON_ACCENT), of(COLOR_TOKEN_ACCENT)) >=
            READABLE);
    REQUIRE(contrast(of(COLOR_TOKEN_HIT_TEXT), of(COLOR_TOKEN_HIT)) >=
            READABLE);
  }
}

TEST_CASE("Marked rows are readable, also when selected, in every theme") {
  for (const ThemeId theme : allThemes()) {
    CAPTURE(Theme::palette(theme).name);
    for (uint8_t i = 0U; i < MARK_COLOR_MAX; ++i) {
      CAPTURE(i);
      const Color mark = Theme::mark(theme, static_cast<MarkColor>(i));
      REQUIRE(contrast(mark, Theme::color(theme, COLOR_TOKEN_TABLE)) >=
              READABLE);
      REQUIRE(contrast(mark, Theme::color(theme, COLOR_TOKEN_SELECTED)) >=
              READABLE);
    }
  }
}

TEST_CASE("Each theme has its own name, which finds it") {
  for (const ThemeId theme : allThemes()) {
    const Palette& palette = Theme::palette(theme);
    CAPTURE(palette.name);
    REQUIRE(Theme::find(palette.name) == theme);
    REQUIRE_FALSE(palette.label.empty());
    REQUIRE(palette.popupCorner > palette.corner);
  }
  REQUIRE_FALSE(Theme::find("").has_value());
  REQUIRE_FALSE(Theme::find("graphite").has_value());
  REQUIRE_FALSE(Theme::find("Graphite Dark").has_value());
}

TEST_CASE("The themes come in pairs, dark before light") {
  for (const ThemeId theme : allThemes()) {
    REQUIRE(Theme::palette(theme).mode ==
            (theme % 2U == 0U ? THEME_MODE_DARK : THEME_MODE_LIGHT));
  }
}

TEST_CASE("The first start uses Graphite in the form of the system") {
  REQUIRE(Theme::forSystem(true) == THEME_ID_GRAPHITE_DARK);
  REQUIRE(Theme::forSystem(false) == THEME_ID_GRAPHITE_LIGHT);
}

TEST_CASE("Applying a theme gives Dear ImGui its colors and corners") {
  ImGui::CreateContext();
  for (const ThemeId theme : allThemes()) {
    CAPTURE(Theme::palette(theme).name);
    Theme::apply(theme);
    const ImGuiStyle& style = ImGui::GetStyle();
    REQUIRE(ImGui::ColorConvertFloat4ToU32(style.Colors[ImGuiCol_WindowBg]) ==
            Theme::packed(Theme::color(theme, COLOR_TOKEN_TABLE)));
    REQUIRE(ImGui::ColorConvertFloat4ToU32(style.Colors[ImGuiCol_Text]) ==
            Theme::packed(Theme::color(theme, COLOR_TOKEN_TEXT)));
    REQUIRE(style.FrameRounding == Theme::palette(theme).corner);
    REQUIRE(style.PopupRounding == Theme::palette(theme).popupCorner);
  }
  ImGui::DestroyContext();
}

}  // namespace
}  // namespace iv::ui
