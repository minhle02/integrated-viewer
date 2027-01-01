#include "iv/ui/FieldButton.h"

#include <imgui.h>
#include <imgui_internal.h>  // the popups that are open

#include <algorithm>
#include <cstdint>

#include "Draw.h"
#include "iv/ui/Icons.h"
#include "iv/ui/Tooltip.h"

namespace iv::ui {
namespace {

constexpr float PADDING = 7.0F;
constexpr float CLEAR_WIDTH = 20.0F;

bool isClearable(const FieldButtonSpec& i_spec) {
  return !i_spec.value.empty() && !i_spec.iconOnly;
}

std::string_view textOf(const FieldButtonSpec& i_spec) {
  return i_spec.value.empty() ? i_spec.hint : i_spec.value;
}

ColorToken edgeOf(const bool i_open) {
  return i_open ? COLOR_TOKEN_FOCUS : COLOR_TOKEN_STRONG;
}

void paint(const FieldButtonSpec& i_spec, const Rect& i_area,
           const Press& i_main, const bool i_open, const Look& i_look) {
  Draw::fill(i_area,
             Draw::color(i_look, i_main.hovered ? COLOR_TOKEN_HOVER
                                                : COLOR_TOKEN_TABLE),
             Draw::corner(i_look));
  Draw::border(i_area,
               i_spec.wrong ? Draw::mark(i_look, MARK_COLOR_RED)
                            : Draw::color(i_look, edgeOf(i_open)),
               Draw::corner(i_look));
  const bool empty = i_spec.value.empty();
  const float left = i_area.min.x + PADDING;
  const float icon = Draw::width(i_look.fonts.text, i_spec.icon);
  const ColorToken iconInk =
      !empty && i_spec.iconOnly ? COLOR_TOKEN_TEXT : COLOR_TOKEN_DIM;
  Draw::text(
      {ImVec2(left, i_area.min.y), ImVec2(left + icon + 1.0F, i_area.max.y)},
      {i_spec.icon, i_look.fonts.text, Draw::color(i_look, iconInk)});
  if (!i_spec.iconOnly) {
    Draw::text(
        {ImVec2(left + icon + SPACING_4, i_area.min.y),
         ImVec2(i_main.area.max.x, i_area.max.y)},
        {textOf(i_spec), i_look.fonts.text,
         Draw::color(i_look, empty ? COLOR_TOKEN_DIM : COLOR_TOKEN_TEXT)});
  }
}

// The ✕ at the right end.
bool clear(const Rect& i_area, const Look& i_look) {
  ImGui::SetCursorScreenPos(ImVec2(i_area.max.x - CLEAR_WIDTH, i_area.min.y));
  const Press press = Draw::press("clear", ImVec2(CLEAR_WIDTH, CONTROL_HEIGHT));
  Tooltip::show("Clear");
  const float icon = Draw::width(i_look.fonts.text, ICON_X);
  Draw::text(
      {ImVec2(press.area.min.x + (CLEAR_WIDTH - icon) / 2.0F, press.area.min.y),
       press.area.max},
      {ICON_X, i_look.fonts.text,
       Draw::color(i_look,
                   press.hovered ? COLOR_TOKEN_TEXT : COLOR_TOKEN_DIM)});
  return press.clicked;
}

// Whether the panel stays open.
bool panel(const Rect& i_button, const Look& i_look,
           const std::function<void()>& i_content) {
  ImGui::SetNextWindowPos(ImVec2(i_button.min.x, i_button.max.y + SPACING_2));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
                      ImVec2(SPACING_12, SPACING_12));
  ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, Draw::popupCorner(i_look));
  const bool shown = ImGui::BeginPopup("panel");
  ImGui::PopStyleVar(2);
  if (!shown) {
    return false;
  }
  // Escape closes a list that is open in the panel first.
  const ImGuiContext& context = *ImGui::GetCurrentContext();
  const bool isLast =
      context.OpenPopupStack.Size == context.BeginPopupStack.Size;
  i_content();
  const bool closes = isLast && ImGui::IsKeyPressed(ImGuiKey_Escape, false);
  if (closes) {
    ImGui::CloseCurrentPopup();
  }
  ImGui::EndPopup();
  return !closes;
}

}  // namespace

float FieldButton::width(const FieldButtonSpec& i_spec, const Look& i_look) {
  float width = PADDING * 2.0F + Draw::width(i_look.fonts.text, i_spec.icon);
  if (!i_spec.iconOnly) {
    width += SPACING_4 + Draw::width(i_look.fonts.text, textOf(i_spec));
  }
  if (isClearable(i_spec)) {
    width += CLEAR_WIDTH - PADDING + SPACING_2;
  }
  return std::max(CONTROL_HEIGHT, width);
}

FieldButtonResult FieldButton::draw(const FieldButtonSpec& i_spec,
                                    const Look& i_look,
                                    const std::function<void()>& i_content) {
  FieldButtonResult result;
  ImGui::PushID(i_spec.id);
  ImGui::BeginGroup();
  const bool clearable = isClearable(i_spec);
  const ImVec2 start = ImGui::GetCursorScreenPos();
  const float whole = width(i_spec, i_look);
  const Rect area{start, ImVec2(start.x + whole, start.y + CONTROL_HEIGHT)};
  const Press main = Draw::press(
      "button",
      ImVec2(clearable ? whole - CLEAR_WIDTH : whole, CONTROL_HEIGHT));
  Tooltip::show(i_spec.tooltip);
  paint(i_spec, area, main, ImGui::IsPopupOpen("panel"), i_look);
  result.isCleared = clearable && clear(area, i_look);
  ImGui::EndGroup();
  if (main.clicked) {
    ImGui::OpenPopup("panel");
    result.isOpened = true;
  }
  result.isOpen = panel(area, i_look, i_content);
  ImGui::PopID();
  return result;
}

}  // namespace iv::ui
