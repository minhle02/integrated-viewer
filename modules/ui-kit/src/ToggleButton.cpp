#include "iv/ui/ToggleButton.h"

#include <algorithm>

#include "Draw.h"
#include "iv/ui/Tooltip.h"

namespace iv::ui {
namespace {

constexpr float NARROWEST = 28.0F;

}  // namespace

bool ToggleButton::draw(const ToggleButtonSpec& i_spec, const Look& i_look) {
  const float text = Draw::width(i_look.fonts.text, i_spec.label);
  const float width = std::max(NARROWEST, text + SPACING_8 * 2.0F);
  ImGui::BeginDisabled(i_spec.disabled);
  const Press press = Draw::press(i_spec.id, ImVec2(width, CONTROL_HEIGHT));
  Tooltip::show(i_spec.tooltip);
  ImGui::EndDisabled();

  if (i_spec.on) {
    Draw::fill(press.area, Draw::color(i_look, COLOR_TOKEN_SELECTED),
               Draw::corner(i_look));
  } else if (press.hovered && !i_spec.disabled) {
    Draw::fill(press.area, Draw::color(i_look, COLOR_TOKEN_HOVER),
               Draw::corner(i_look));
  }
  Draw::border(
      press.area,
      Draw::color(i_look, i_spec.on ? COLOR_TOKEN_FOCUS : COLOR_TOKEN_LINE),
      Draw::corner(i_look));
  uint32_t color = Draw::color(
      i_look, i_spec.disabled ? COLOR_TOKEN_FAINT : COLOR_TOKEN_DIM);
  if (i_spec.on) {
    color = i_spec.mark ? Draw::mark(i_look, *i_spec.mark)
                        : Draw::color(i_look, COLOR_TOKEN_TEXT);
  }
  const float left = press.area.min.x + (width - text) / 2.0F;
  Draw::text({ImVec2(left, press.area.min.y), press.area.max},
             {i_spec.label, i_look.fonts.text, color});
  return press.clicked;
}

}  // namespace iv::ui
