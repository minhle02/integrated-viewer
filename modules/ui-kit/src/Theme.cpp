#include "iv/ui/Theme.h"

#include <imgui.h>

#include <cassert>
#include <cstdint>
#include <optional>
#include <string_view>

namespace iv::ui {
namespace {

constexpr float BORDER = 1.0F;
// How much of the window shows through behind a dialog is darkened, in each
// theme.
constexpr float DIM_DARK = 0.5F;
constexpr float DIM_LIGHT = 0.25F;

ImVec4 vector(const Color i_color) {
  return ImGui::ColorConvertU32ToFloat4(Theme::packed(i_color));
}

}  // namespace

const Palette& Theme::palette(const ThemeId i_id) {
  assert(i_id < THEME_ID_MAX);
  return PALETTES.at(i_id);
}

Color Theme::color(const ThemeId i_id, const ColorToken i_token) {
  assert(i_token < COLOR_TOKEN_MAX);
  return palette(i_id).colors.at(i_token);
}

Color Theme::mark(const ThemeId i_id, const MarkColor i_mark) {
  assert(i_mark < MARK_COLOR_MAX);
  return palette(i_id).marks.at(i_mark);
}

std::optional<ThemeId> Theme::find(const std::string_view i_name) {
  for (uint8_t id = 0U; id < THEME_ID_MAX; ++id) {
    if (PALETTES.at(id).name == i_name) {
      return static_cast<ThemeId>(id);
    }
  }
  return std::nullopt;
}

ThemeId Theme::forSystem(const bool i_systemPrefersDark) {
  return i_systemPrefersDark ? THEME_ID_GRAPHITE_DARK : THEME_ID_GRAPHITE_LIGHT;
}

uint32_t Theme::packed(const Color i_color) {
  return IM_COL32(i_color.red, i_color.green, i_color.blue, 255U);
}

void Theme::apply(const ThemeId i_id) {
  const Palette& theme = palette(i_id);
  const ThemeMode mode = theme.mode;
  const auto of = [i_id](const ColorToken i_token) {
    return vector(color(i_id, i_token));
  };
  const ImVec4 none(0.0F, 0.0F, 0.0F, 0.0F);

  ImGuiStyle& style = ImGui::GetStyle();
  // Dear ImGui's own theme first, for the few colors not set below.
  if (mode == THEME_MODE_LIGHT) {
    ImGui::StyleColorsLight(&style);
  } else {
    ImGui::StyleColorsDark(&style);
  }

  ImVec4* const colors = style.Colors;
  colors[ImGuiCol_Text] = of(COLOR_TOKEN_TEXT);
  colors[ImGuiCol_TextDisabled] = of(COLOR_TOKEN_DIM);
  colors[ImGuiCol_WindowBg] = of(COLOR_TOKEN_TABLE);
  colors[ImGuiCol_ChildBg] = none;
  colors[ImGuiCol_PopupBg] = of(COLOR_TOKEN_RAISED);
  colors[ImGuiCol_Border] = of(COLOR_TOKEN_STRONG);
  colors[ImGuiCol_BorderShadow] = none;
  colors[ImGuiCol_FrameBg] = of(COLOR_TOKEN_TABLE);
  colors[ImGuiCol_FrameBgHovered] = of(COLOR_TOKEN_HOVER);
  colors[ImGuiCol_FrameBgActive] = of(COLOR_TOKEN_HOVER);
  colors[ImGuiCol_TitleBg] = of(COLOR_TOKEN_BAR);
  colors[ImGuiCol_TitleBgActive] = of(COLOR_TOKEN_BAR);
  colors[ImGuiCol_TitleBgCollapsed] = of(COLOR_TOKEN_BAR);
  colors[ImGuiCol_MenuBarBg] = of(COLOR_TOKEN_BAR);
  colors[ImGuiCol_ScrollbarBg] = of(COLOR_TOKEN_PANEL);
  colors[ImGuiCol_ScrollbarGrab] = of(COLOR_TOKEN_STRONG);
  colors[ImGuiCol_ScrollbarGrabHovered] = of(COLOR_TOKEN_FAINT);
  colors[ImGuiCol_ScrollbarGrabActive] = of(COLOR_TOKEN_FAINT);
  colors[ImGuiCol_CheckMark] = of(COLOR_TOKEN_ACCENT);
  colors[ImGuiCol_CheckboxSelectedBg] = of(COLOR_TOKEN_TABLE);
  colors[ImGuiCol_SliderGrab] = of(COLOR_TOKEN_ACCENT);
  colors[ImGuiCol_SliderGrabActive] = of(COLOR_TOKEN_ACCENT);
  colors[ImGuiCol_Button] = of(COLOR_TOKEN_RAISED);
  colors[ImGuiCol_ButtonHovered] = of(COLOR_TOKEN_HOVER);
  colors[ImGuiCol_ButtonActive] = of(COLOR_TOKEN_STRONG);
  colors[ImGuiCol_Header] = of(COLOR_TOKEN_SELECTED);
  colors[ImGuiCol_HeaderHovered] = of(COLOR_TOKEN_HOVER);
  colors[ImGuiCol_HeaderActive] = of(COLOR_TOKEN_SELECTED);
  colors[ImGuiCol_Separator] = of(COLOR_TOKEN_LINE);
  colors[ImGuiCol_SeparatorHovered] = of(COLOR_TOKEN_STRONG);
  colors[ImGuiCol_SeparatorActive] = of(COLOR_TOKEN_FOCUS);
  colors[ImGuiCol_InputTextCursor] = of(COLOR_TOKEN_TEXT);
  colors[ImGuiCol_TableHeaderBg] = of(COLOR_TOKEN_BAR);
  colors[ImGuiCol_TableBorderStrong] = of(COLOR_TOKEN_STRONG);
  colors[ImGuiCol_TableBorderLight] = of(COLOR_TOKEN_LINE);
  colors[ImGuiCol_TableRowBg] = none;
  colors[ImGuiCol_TableRowBgAlt] = none;
  colors[ImGuiCol_TextLink] = of(COLOR_TOKEN_FOCUS);
  colors[ImGuiCol_TextSelectedBg] = of(COLOR_TOKEN_SELECTED);
  colors[ImGuiCol_NavCursor] = of(COLOR_TOKEN_FOCUS);
  // Behind a dialog the window is darkened, in both themes.
  colors[ImGuiCol_ModalWindowDimBg] =
      ImVec4(0.0F, 0.0F, 0.0F, mode == THEME_MODE_LIGHT ? DIM_LIGHT : DIM_DARK);

  style.WindowRounding = 0.0F;
  style.ChildRounding = 0.0F;
  style.FrameRounding = theme.corner;
  style.PopupRounding = theme.popupCorner;
  style.GrabRounding = theme.corner;
  style.ScrollbarRounding = 0.0F;
  style.WindowBorderSize = 0.0F;
  style.FrameBorderSize = BORDER;
  style.PopupBorderSize = BORDER;
  style.WindowPadding = ImVec2(SPACING_8, SPACING_8);
  style.ItemSpacing = ImVec2(SPACING_8, SPACING_4);
  style.ItemInnerSpacing = ImVec2(SPACING_4, SPACING_4);
  // A control is CONTROL_HEIGHT high: the font's height and this above and
  // below.
  style.FramePadding =
      ImVec2(SPACING_8, (CONTROL_HEIGHT - style.FontSizeBase) / 2.0F);
}

}  // namespace iv::ui
