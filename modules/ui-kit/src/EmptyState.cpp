#include "iv/ui/EmptyState.h"

#include <algorithm>

#include "Draw.h"
#include "iv/ui/Button.h"

namespace iv::ui {

bool EmptyState::draw(const EmptyStateSpec& i_spec, const Look& i_look) {
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const ImVec2 space = ImGui::GetContentRegionAvail();
  const bool button = !i_spec.action.empty();
  const bool noted = !i_spec.note.empty();
  const float height = CONTROL_HEIGHT +
                       (button ? CONTROL_HEIGHT + SPACING_8 : 0.0F) +
                       (noted ? CONTROL_HEIGHT + SPACING_8 : 0.0F);
  const float top = at.y + std::max(0.0F, (space.y - height) / 2.0F);
  const float middle = at.x + space.x / 2.0F;

  const float text = Draw::width(i_look.fonts.text, i_spec.message);
  const float left = std::max(at.x, middle - text / 2.0F);
  Draw::text({ImVec2(left, top), ImVec2(at.x + space.x, top + CONTROL_HEIGHT)},
             {i_spec.message, i_look.fonts.text,
              Draw::color(i_look, COLOR_TOKEN_DIM)});
  bool clicked = false;
  if (button) {
    const float width =
        std::max(CONTROL_HEIGHT, Draw::width(i_look.fonts.text, i_spec.action) +
                                     SPACING_8 * 2.0F);
    ImGui::SetCursorScreenPos(
        ImVec2(middle - width / 2.0F, top + CONTROL_HEIGHT + SPACING_8));
    clicked = Button::draw({.id = i_spec.id, .label = i_spec.action}, i_look);
  }
  if (noted) {
    const float width = Draw::width(i_look.fonts.text, i_spec.note);
    const float under = top + height - CONTROL_HEIGHT;
    Draw::text(
        {ImVec2(std::max(at.x, middle - width / 2.0F), under),
         ImVec2(at.x + space.x, under + CONTROL_HEIGHT)},
        {i_spec.note, i_look.fonts.text, Draw::color(i_look, COLOR_TOKEN_DIM)});
  }
  // The space is taken whole.
  ImGui::SetCursorScreenPos(at);
  ImGui::Dummy(space);
  return clicked;
}

}  // namespace iv::ui
