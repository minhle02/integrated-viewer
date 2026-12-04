#include "iv/ui/Dropdown.h"

#include <imgui.h>

#include <algorithm>

#include "Draw.h"
#include "iv/ui/Icons.h"

namespace iv::ui {
namespace {

// The button that opens the list.
bool button(const DropdownSpec& i_spec, const Look& i_look) {
  ImGui::BeginDisabled(i_spec.disabled);
  const Press press =
      Draw::press("button", ImVec2(i_spec.width, CONTROL_HEIGHT));
  ImGui::EndDisabled();

  const bool open = ImGui::IsPopupOpen("list");
  ColorToken back = COLOR_TOKEN_RAISED;
  if (open) {
    back = COLOR_TOKEN_SELECTED;
  } else if (press.hovered && !i_spec.disabled) {
    back = COLOR_TOKEN_HOVER;
  }
  Draw::fill(press.area, Draw::color(i_look, back), CORNER_RADIUS);
  Draw::border(
      press.area,
      Draw::color(i_look, open ? COLOR_TOKEN_FOCUS : COLOR_TOKEN_STRONG),
      CORNER_RADIUS);

  uint32_t ink = Draw::color(i_look, COLOR_TOKEN_TEXT);
  if (i_spec.wrong) {
    ink = Draw::mark(i_look, MARK_COLOR_RED);
  } else if (i_spec.disabled) {
    // Still read, such as the device a stream comes from.
    ink = Draw::color(i_look, COLOR_TOKEN_DIM);
  }
  float left = press.area.min.x + SPACING_8;
  if (!i_spec.icon.empty()) {
    const float width = Draw::width(i_look.fonts.text, i_spec.icon);
    Draw::text({ImVec2(left, press.area.min.y),
                ImVec2(left + width + 1.0F, press.area.max.y)},
               {i_spec.icon, i_look.fonts.text, ink});
    left += width + SPACING_4 + SPACING_2;
  }
  const float chevron = press.area.max.x - SPACING_8 - ICON_SIZE;
  Draw::text({ImVec2(left, press.area.min.y),
              ImVec2(chevron - SPACING_4, press.area.max.y)},
             {i_spec.label, i_look.fonts.text, ink});
  Draw::text({ImVec2(chevron, press.area.min.y),
              ImVec2(press.area.max.x, press.area.max.y)},
             {ICON_CHEVRON_DOWN, i_look.fonts.text,
              Draw::color(i_look, COLOR_TOKEN_DIM)});
  return press.clicked;
}

// One line of the list. Whether it was chosen.
bool option(const DropdownOption& i_option, const bool i_chosen,
            const DropdownSpec& i_spec, const Look& i_look) {
  const float width = std::max(i_spec.width, i_spec.listWidth);
  const Press press = Draw::press("option", ImVec2(width, CONTROL_HEIGHT));
  const bool usable = !i_option.disabled;
  if (i_chosen) {
    Draw::fill(press.area, Draw::color(i_look, COLOR_TOKEN_SELECTED));
  } else if (usable && press.hovered) {
    Draw::fill(press.area, Draw::color(i_look, COLOR_TOKEN_HOVER));
  }
  const Rect inside{ImVec2(press.area.min.x + SPACING_12, press.area.min.y),
                    ImVec2(press.area.max.x - SPACING_12, press.area.max.y)};
  const FontRef font = i_spec.monospace ? i_look.fonts.log : i_look.fonts.text;
  Draw::text(inside, {i_option.label, font,
                      Draw::color(i_look, usable ? COLOR_TOKEN_TEXT
                                                 : COLOR_TOKEN_FAINT)});
  if (!i_option.note.empty()) {
    const FontRef small{i_look.fonts.text.font, i_look.fonts.header.size};
    Draw::text(inside,
               {i_option.note, small, Draw::color(i_look, COLOR_TOKEN_DIM),
                TEXT_ALIGN_RIGHT});
  }
  return usable && press.clicked;
}

std::optional<size_t> list(const DropdownSpec& i_spec, const Look& i_look) {
  std::optional<size_t> clicked;
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0F, 0.0F));
  if (i_spec.options.empty()) {
    const float width = std::max(i_spec.width, i_spec.listWidth);
    const Press space = Draw::press("none", ImVec2(width, CONTROL_HEIGHT));
    Draw::text({ImVec2(space.area.min.x + SPACING_12, space.area.min.y),
                space.area.max},
               {i_spec.empty, i_look.fonts.text,
                Draw::color(i_look, COLOR_TOKEN_DIM)});
  }
  for (size_t index = 0U; index < i_spec.options.size(); ++index) {
    ImGui::PushID(static_cast<int>(index));
    if (option(i_spec.options[index], i_spec.chosen == index, i_spec, i_look)) {
      clicked = index;
    }
    ImGui::PopID();
  }
  ImGui::PopStyleVar();
  return clicked;
}

}  // namespace

std::optional<size_t> Dropdown::draw(const DropdownSpec& i_spec,
                                     const Look& i_look) {
  ImGui::PushID(i_spec.id);
  const ImVec2 at = ImGui::GetCursorScreenPos();
  if (button(i_spec, i_look)) {
    ImGui::OpenPopup("list");
  }
  // The popup is a window of its own, so it must not move the next item.
  ImGui::SetNextWindowPos(ImVec2(at.x, at.y + CONTROL_HEIGHT + SPACING_2));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, SPACING_4));
  ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, CORNER_RADIUS);
  const bool shown = ImGui::BeginPopup("list");
  ImGui::PopStyleVar(2);
  std::optional<size_t> clicked;
  if (shown) {
    clicked = list(i_spec, i_look);
    if (clicked || i_spec.disabled ||
        ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }
  ImGui::PopID();
  return clicked;
}

}  // namespace iv::ui
