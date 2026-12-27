#include "iv/ui/PaintedText.h"

#include <imgui.h>

#include <algorithm>
#include <vector>

#include "CellLine.h"
#include "Draw.h"
#include "iv/ui/Tooltip.h"

namespace iv::ui {

void PaintedText::draw(const PaintedTextSpec& i_spec, const Look& i_look) {
  const FontRef& font = i_look.fonts.log;
  const float width =
      std::min(i_spec.width, Draw::width(font, i_spec.text) + SPACING_8 * 2.0F);
  const Press press = Draw::press(
      i_spec.id, ImVec2(width, ImGui::GetTextLineHeight() + SPACING_2 * 2.0F));
  const Rect& area = press.area;
  Draw::fill(area, Draw::color(i_look, COLOR_TOKEN_TABLE),
             Draw::corner(i_look));
  Draw::border(area, Draw::color(i_look, COLOR_TOKEN_LINE),
               Draw::corner(i_look));
  const CellInk ink{font, Draw::color(i_look, COLOR_TOKEN_TEXT),
                    Draw::color(i_look, COLOR_TOKEN_HIT),
                    Draw::color(i_look, COLOR_TOKEN_HIT_TEXT)};
  std::vector<TextPiece> pieces;
  CellLine::draw(ink,
                 {ImVec2(area.min.x + SPACING_8, area.min.y),
                  ImVec2(area.max.x - SPACING_8, area.max.y)},
                 {i_spec.text, {}, i_spec.paints}, TEXT_ALIGN_LEFT, pieces);
  Tooltip::show(i_spec.text);
}

}  // namespace iv::ui
