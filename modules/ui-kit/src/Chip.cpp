#include "iv/ui/Chip.h"

#include <imgui.h>

#include "Draw.h"
#include "iv/ui/Tokens.h"

namespace iv::ui {
namespace {

constexpr float HEIGHT = 20.0F;

}  // namespace

float Chip::width(const ChipSpec& i_spec, const Look& i_look) {
  return Draw::width(i_look.fonts.text, i_spec.text) + 2.0F * SPACING_8;
}

void Chip::draw(const ChipSpec& i_spec, const Look& i_look) {
  const float wide = width(i_spec, i_look);
  const ImVec2 at = ImGui::GetCursorScreenPos();
  ImGui::Dummy(ImVec2(wide, CONTROL_HEIGHT));
  const float top = at.y + (CONTROL_HEIGHT - HEIGHT) / 2.0F;
  const Rect area{ImVec2(at.x, top), ImVec2(at.x + wide, top + HEIGHT)};
  const uint32_t red = Draw::mark(i_look, MARK_COLOR_RED);
  // The colors of a toggle button that is on.
  Draw::fill(area,
             Draw::color(i_look, i_spec.wrong ? COLOR_TOKEN_RAISED
                                              : COLOR_TOKEN_SELECTED),
             HEIGHT / 2.0F);
  Draw::border(area,
               i_spec.wrong ? red : Draw::color(i_look, COLOR_TOKEN_FOCUS),
               HEIGHT / 2.0F);
  Draw::text({ImVec2(area.min.x + SPACING_8, area.min.y), area.max},
             {i_spec.text, i_look.fonts.text,
              i_spec.wrong ? red : Draw::color(i_look, COLOR_TOKEN_TEXT)});
}

}  // namespace iv::ui
