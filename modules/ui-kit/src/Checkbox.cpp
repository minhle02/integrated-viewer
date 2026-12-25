#include "iv/ui/Checkbox.h"

#include "Draw.h"

namespace iv::ui {

bool Checkbox::draw(const CheckboxSpec& i_spec, const Look& i_look) {
  float width = Draw::CHECK_BOX;
  if (!i_spec.label.empty()) {
    width += SPACING_4 + Draw::width(i_look.fonts.text, i_spec.label);
  }
  const Press press = Draw::press(i_spec.id, ImVec2(width, CONTROL_HEIGHT));

  const float top =
      press.area.min.y + (CONTROL_HEIGHT - Draw::CHECK_BOX) / 2.0F;
  Draw::checkBox(ImVec2(press.area.min.x, top), CONTROL_HEIGHT, i_spec.checked,
                 press.hovered, i_look);
  if (!i_spec.label.empty()) {
    const float left = press.area.min.x + Draw::CHECK_BOX + SPACING_4;
    Draw::text({ImVec2(left, press.area.min.y), press.area.max},
               {i_spec.label, i_look.fonts.text,
                Draw::color(i_look, COLOR_TOKEN_TEXT)});
  }
  return press.clicked;
}

}  // namespace iv::ui
