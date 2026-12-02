#include <imgui.h>

#include <algorithm>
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

TEST_CASE("Text is readable on what is behind it, in both themes") {
  for (const ThemeMode mode : {THEME_MODE_DARK, THEME_MODE_LIGHT}) {
    CAPTURE(mode);
    const auto of = [mode](const ColorToken i_token) {
      return Theme::color(mode, i_token);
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

TEST_CASE("Marked rows are readable, also when selected") {
  for (const ThemeMode mode : {THEME_MODE_DARK, THEME_MODE_LIGHT}) {
    CAPTURE(mode);
    for (uint8_t i = 0U; i < MARK_COLOR_MAX; ++i) {
      CAPTURE(i);
      const Color mark = Theme::mark(mode, static_cast<MarkColor>(i));
      REQUIRE(contrast(mark, Theme::color(mode, COLOR_TOKEN_TABLE)) >=
              READABLE);
      REQUIRE(contrast(mark, Theme::color(mode, COLOR_TOKEN_SELECTED)) >=
              READABLE);
    }
  }
}

TEST_CASE("Applying a theme gives Dear ImGui its colors") {
  ImGui::CreateContext();
  for (const ThemeMode mode : {THEME_MODE_DARK, THEME_MODE_LIGHT}) {
    Theme::apply(mode);
    const ImVec4* const colors = ImGui::GetStyle().Colors;
    REQUIRE(ImGui::ColorConvertFloat4ToU32(colors[ImGuiCol_WindowBg]) ==
            Theme::packed(Theme::color(mode, COLOR_TOKEN_TABLE)));
    REQUIRE(ImGui::ColorConvertFloat4ToU32(colors[ImGuiCol_Text]) ==
            Theme::packed(Theme::color(mode, COLOR_TOKEN_TEXT)));
  }
  ImGui::DestroyContext();
}

}  // namespace
}  // namespace iv::ui
