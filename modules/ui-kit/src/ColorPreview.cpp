#include "iv/ui/ColorPreview.h"

#include <imgui.h>

#include <cstdint>

#include "Draw.h"

namespace iv::ui {
namespace {

// Around the word, inside its highlight.
constexpr float INK_PADDING = 4.0F;

}  // namespace

float ColorPreview::width(const ColorPreviewSpec& i_spec, const Look& i_look) {
  return Draw::width(i_look.fonts.log, i_spec.text) + SPACING_12 * 2.0F;
}

void ColorPreview::draw(const ColorPreviewSpec& i_spec, const Look& i_look) {
  ImGui::PushID(i_spec.id);
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const Rect box{at,
                 ImVec2(at.x + width(i_spec, i_look), at.y + CONTROL_HEIGHT)};
  ImGui::Dummy(ImVec2(box.max.x - box.min.x, CONTROL_HEIGHT));
  Draw::fill(box, Draw::color(i_look, COLOR_TOKEN_TABLE), Draw::corner(i_look));
  Draw::border(box, Draw::color(i_look, COLOR_TOKEN_LINE),
               Draw::corner(i_look));

  const FontRef font = i_look.fonts.log;
  const float wordWidth = Draw::width(font, i_spec.text);
  const Rect word{ImVec2(box.min.x + SPACING_12, box.min.y),
                  ImVec2(box.min.x + SPACING_12 + wordWidth + 1.0F, box.max.y)};
  uint32_t ink = Draw::color(i_look, COLOR_TOKEN_TEXT);
  if (i_spec.look) {
    const UserColor color = i_spec.look->color;
    if (i_spec.look->style == USER_COLOR_STYLE_HIGHLIGHT) {
      const float top = box.min.y + (CONTROL_HEIGHT - font.size) / 2.0F;
      Draw::fill(
          {ImVec2(word.min.x - INK_PADDING, top - SPACING_2),
           ImVec2(word.max.x + INK_PADDING, top + font.size + SPACING_2)},
          Draw::user(color), SPACING_2);
      ink = Draw::userInk(color);
    } else {
      ink = Draw::user(color);
    }
  }
  Draw::text(word, {i_spec.text, font, ink});
  ImGui::PopID();
}

}  // namespace iv::ui
