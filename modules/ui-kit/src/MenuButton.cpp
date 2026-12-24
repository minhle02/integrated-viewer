#include "iv/ui/MenuButton.h"

#include <imgui.h>

#include <cstdint>

#include "Draw.h"
#include "iv/ui/Icons.h"
#include "iv/ui/Tooltip.h"

namespace iv::ui {
namespace {

// Room at each end of the button, and between its label and the chevron.
constexpr float PADDING = SPACING_8;

}  // namespace

float MenuButton::width(const MenuButtonSpec& i_spec, const Look& i_look) {
  return PADDING + Draw::width(i_look.fonts.text, i_spec.label) + SPACING_4 +
         ICON_SIZE + PADDING;
}

bool MenuButton::draw(const MenuButtonSpec& i_spec, const Look& i_look,
                      const std::function<bool()>& i_content) {
  ImGui::PushID(i_spec.id);
  ImGui::BeginDisabled(i_spec.disabled);
  const Press press =
      Draw::press("button", ImVec2(width(i_spec, i_look), CONTROL_HEIGHT));
  Tooltip::show(i_spec.tooltip);
  ImGui::EndDisabled();

  // Flat, until the mouse is on it or its panel is open.
  const bool open = ImGui::IsPopupOpen("panel");
  if (open) {
    Draw::fill(press.area, Draw::color(i_look, COLOR_TOKEN_RAISED),
               Draw::corner(i_look));
    Draw::border(press.area, Draw::color(i_look, COLOR_TOKEN_STRONG),
                 Draw::corner(i_look));
  } else if (press.hovered && !i_spec.disabled) {
    Draw::fill(press.area, Draw::color(i_look, COLOR_TOKEN_HOVER),
               Draw::corner(i_look));
  }
  const uint32_t ink = Draw::color(
      i_look, i_spec.disabled ? COLOR_TOKEN_FAINT : COLOR_TOKEN_TEXT);
  const float chevron = press.area.max.x - PADDING - ICON_SIZE;
  Draw::text({ImVec2(press.area.min.x + PADDING, press.area.min.y),
              ImVec2(chevron, press.area.max.y)},
             {i_spec.label, i_look.fonts.text, ink});
  Draw::text({ImVec2(chevron, press.area.min.y), press.area.max},
             {ICON_CHEVRON_DOWN, i_look.fonts.text,
              Draw::color(i_look, i_spec.disabled ? COLOR_TOKEN_FAINT
                                                  : COLOR_TOKEN_DIM)});
  if (press.clicked && !i_spec.disabled) {
    ImGui::OpenPopup("panel");
  }

  // Under the button, with its right edge under the button's. The panel is a
  // window of its own, so it does not move the next item.
  ImGui::SetNextWindowPos(
      ImVec2(press.area.max.x, press.area.max.y + SPACING_2), ImGuiCond_Always,
      ImVec2(1.0F, 0.0F));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
                      ImVec2(SPACING_12, SPACING_12));
  ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, Draw::popupCorner(i_look));
  const bool shown = ImGui::BeginPopup("panel");
  ImGui::PopStyleVar(2);
  bool openAfter = false;
  if (shown) {
    const bool done = i_content && i_content();
    if (done || i_spec.disabled ||
        ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
      ImGui::CloseCurrentPopup();
    } else {
      openAfter = true;
    }
    ImGui::EndPopup();
  }
  ImGui::PopID();
  return openAfter;
}

}  // namespace iv::ui
