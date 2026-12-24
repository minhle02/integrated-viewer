#include "iv/ui/Checkbox.h"

#include "Draw.h"
#include "iv/ui/Icons.h"

namespace iv::ui {
namespace {

constexpr float BOX = 14.0F;

}  // namespace

bool Checkbox::draw(const CheckboxSpec& i_spec, const Look& i_look) {
  float width = BOX;
  if (!i_spec.label.empty()) {
    width += SPACING_4 + Draw::width(i_look.fonts.text, i_spec.label);
  }
  const Press press = Draw::press(i_spec.id, ImVec2(width, CONTROL_HEIGHT));

  const float top = press.area.min.y + (CONTROL_HEIGHT - BOX) / 2.0F;
  const Rect box{ImVec2(press.area.min.x, top),
                 ImVec2(press.area.min.x + BOX, top + BOX)};
  if (i_spec.checked) {
    Draw::fill(box, Draw::color(i_look, COLOR_TOKEN_ACCENT),
               Draw::corner(i_look));
    // The tick is an icon as wide as the box. It is given room to spare, and
    // the height of the control, where icons sit level with text.
    Draw::text({ImVec2(box.min.x, press.area.min.y),
                ImVec2(box.max.x + SPACING_4, press.area.max.y)},
               {ICON_CHECK, i_look.fonts.text,
                Draw::color(i_look, COLOR_TOKEN_ON_ACCENT)});
  } else {
    Draw::fill(box,
               Draw::color(i_look, press.hovered ? COLOR_TOKEN_HOVER
                                                 : COLOR_TOKEN_TABLE),
               Draw::corner(i_look));
    Draw::border(box, Draw::color(i_look, COLOR_TOKEN_STRONG),
                 Draw::corner(i_look));
  }
  if (!i_spec.label.empty()) {
    Draw::text(
        {ImVec2(box.max.x + SPACING_4, press.area.min.y), press.area.max},
        {i_spec.label, i_look.fonts.text,
         Draw::color(i_look, COLOR_TOKEN_TEXT)});
  }
  return press.clicked;
}

}  // namespace iv::ui
