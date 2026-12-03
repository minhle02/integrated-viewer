#include "iv/ui/ContextMenu.h"

#include <imgui.h>

#include "Draw.h"

namespace iv::ui {
namespace {

constexpr float WIDTH = 220.0F;
// The line between two groups, with the room above and below it.
constexpr float SEPARATOR_HEIGHT = SPACING_8 + 1.0F;

void separator(const Look& i_look) {
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float y = at.y + SPACING_4;
  Draw::fill({ImVec2(at.x, y), ImVec2(at.x + WIDTH, y + 1.0F)},
             Draw::color(i_look, COLOR_TOKEN_LINE));
  ImGui::Dummy(ImVec2(WIDTH, SEPARATOR_HEIGHT));
}

// One line of the menu. Whether it was chosen.
bool item(const MenuItem& i_item, const Look& i_look) {
  const Press press = Draw::press("item", ImVec2(WIDTH, CONTROL_HEIGHT));
  const bool usable = !i_item.disabled;
  if (usable && press.hovered) {
    Draw::fill(press.area, Draw::color(i_look, COLOR_TOKEN_SELECTED));
  }
  const Rect inside{ImVec2(press.area.min.x + SPACING_12, press.area.min.y),
                    ImVec2(press.area.max.x - SPACING_12, press.area.max.y)};
  Draw::text(inside, {i_item.label, i_look.fonts.text,
                      Draw::color(i_look, usable ? COLOR_TOKEN_TEXT
                                                 : COLOR_TOKEN_FAINT)});
  if (!i_item.shortcut.empty()) {
    Draw::text(inside,
               {i_item.shortcut, i_look.fonts.text,
                Draw::color(i_look, COLOR_TOKEN_DIM), TEXT_ALIGN_RIGHT});
  }
  return usable && press.clicked;
}

}  // namespace

ContextMenuResult ContextMenu::draw(const ContextMenuSpec& i_spec,
                                    const Look& i_look) {
  if (i_spec.open && !i_spec.items.empty()) {
    ImGui::OpenPopup(i_spec.id);
  }
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, SPACING_4));
  ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, CORNER_RADIUS);
  const bool shown = ImGui::BeginPopup(i_spec.id);
  ImGui::PopStyleVar(2);
  if (!shown) {
    return {};
  }
  ContextMenuResult result{std::nullopt, true};
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0F, 0.0F));
  for (size_t index = 0U; index < i_spec.items.size(); ++index) {
    const MenuItem& entry = i_spec.items[index];
    if (entry.separated) {
      separator(i_look);
    }
    ImGui::PushID(static_cast<int>(index));
    if (item(entry, i_look)) {
      result.chosen = index;
    }
    ImGui::PopID();
  }
  ImGui::PopStyleVar();
  if (result.chosen || i_spec.items.empty() ||
      ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
    ImGui::CloseCurrentPopup();
  }
  ImGui::EndPopup();
  return result;
}

}  // namespace iv::ui
