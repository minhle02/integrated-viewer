#include "iv/ui/Button.h"

#include <algorithm>
#include <string>

#include "Draw.h"
#include "iv/ui/Tooltip.h"

namespace iv::ui {
namespace {

struct Colors {
  uint32_t back = 0U;
  uint32_t edge = 0U;
  uint32_t text = 0U;
};

Colors colors(const ButtonSpec& i_spec, const Press& i_press,
              const Look& i_look) {
  if (i_spec.disabled) {
    return {0U, Draw::color(i_look, COLOR_TOKEN_LINE),
            Draw::color(i_look, COLOR_TOKEN_FAINT)};
  }
  if (i_spec.kind == BUTTON_KIND_PRIMARY) {
    const uint32_t accent = Draw::color(i_look, COLOR_TOKEN_ACCENT);
    return {accent,
            i_press.hovered ? Draw::color(i_look, COLOR_TOKEN_FOCUS) : accent,
            Draw::color(i_look, COLOR_TOKEN_ON_ACCENT)};
  }
  ColorToken back = COLOR_TOKEN_RAISED;
  if (i_press.held) {
    back = COLOR_TOKEN_STRONG;
  } else if (i_press.hovered) {
    back = COLOR_TOKEN_HOVER;
  }
  return {Draw::color(i_look, back), Draw::color(i_look, COLOR_TOKEN_STRONG),
          Draw::color(i_look, COLOR_TOKEN_TEXT)};
}

}  // namespace

bool Button::draw(const ButtonSpec& i_spec, const Look& i_look) {
  std::string content(i_spec.icon);
  if (!content.empty() && !i_spec.label.empty()) {
    content += ' ';
  }
  content += i_spec.label;
  const float text = Draw::width(i_look.fonts.text, content);
  const float width = i_spec.width > 0.0F
                          ? i_spec.width
                          : std::max(CONTROL_HEIGHT, text + SPACING_8 * 2.0F);

  ImGui::BeginDisabled(i_spec.disabled);
  const Press press = Draw::press(i_spec.id, ImVec2(width, CONTROL_HEIGHT));
  Tooltip::show(i_spec.tooltip);
  ImGui::EndDisabled();

  const Colors paint = colors(i_spec, press, i_look);
  Draw::fill(press.area, paint.back, Draw::corner(i_look));
  Draw::border(press.area, paint.edge, Draw::corner(i_look));
  const float left = press.area.min.x + (width - text) / 2.0F;
  Draw::text({ImVec2(left, press.area.min.y),
              ImVec2(press.area.max.x, press.area.max.y)},
             {content, i_look.fonts.text, paint.text});
  return press.clicked;
}

}  // namespace iv::ui
