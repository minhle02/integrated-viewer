#include "CellLine.h"

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <memory>
#include <string_view>

#include "iv/ui/TextCut.h"

namespace iv::ui {
namespace {

float widthOf(const FontRef& i_font, const std::string_view i_text) {
  return i_font.font
      ->CalcTextSizeA(i_font.size, FLT_MAX, 0.0F,
                      std::to_address(i_text.begin()),
                      std::to_address(i_text.end()))
      .x;
}

// Draws a piece of a line from i_at and gives where it ends.
float piece(const FontRef& i_font, const Rect& i_area, const ImVec2& i_at,
            const uint32_t i_color, const std::string_view i_text) {
  // Clipped as it is made, which costs no further draw call.
  const ImVec4 clip(i_area.min.x, i_area.min.y, i_area.max.x, i_area.max.y);
  ImGui::GetWindowDrawList()->AddText(
      i_font.font, i_font.size, i_at, i_color, std::to_address(i_text.begin()),
      std::to_address(i_text.end()), 0.0F, &clip);
  return i_at.x + widthOf(i_font, i_text);
}

// One piece of a line, with its background if it has one. Gives where the next
// starts.
float painted(const CellInk& i_ink, const Rect& i_area, const ImVec2& i_at,
              const TextPiece& i_piece, const std::string_view i_text) {
  std::optional<uint32_t> back;
  uint32_t color = i_ink.text;
  if (i_piece.kind == TEXT_PIECE_KIND_HIT) {
    back = i_ink.hit;
    color = i_ink.hitText;
  } else if (i_piece.kind == TEXT_PIECE_KIND_PAINT) {
    if (i_piece.look.style == USER_COLOR_STYLE_HIGHLIGHT) {
      back = Draw::user(i_piece.look.color);
      color = Draw::userInk(i_piece.look.color);
    } else {
      // Over a highlighted row, a color of text alone could not be read.
      back = i_ink.under;
      color = Draw::user(i_piece.look.color);
    }
  }
  if (back) {
    const float right =
        std::min(i_area.max.x, i_at.x + widthOf(i_ink.font, i_text));
    Draw::fill({i_at, ImVec2(right, i_at.y + i_ink.font.size)}, *back);
  }
  return piece(i_ink.font, i_area, i_at, color, i_text);
}

}  // namespace

void CellLine::draw(const CellInk& i_ink, const Rect& i_area,
                    const TableCell& i_cell, const TextAlign i_align,
                    std::vector<TextPiece>& o_pieces) {
  const CutText cut =
      TextCut::fit(i_ink.font, i_cell.text, i_area.max.x - i_area.min.x);
  const std::string_view shown = i_cell.text.substr(0U, cut.length);
  float x = i_area.min.x;
  if (i_align == TEXT_ALIGN_RIGHT) {
    const float width =
        cut.width + (cut.cut ? widthOf(i_ink.font, TextCut::DOTS) : 0.0F);
    x = std::max(i_area.min.x, i_area.max.x - width);
  }
  const float y =
      i_area.min.y + (i_area.max.y - i_area.min.y - i_ink.font.size) / 2.0F;

  // Most cells are plain, and are drawn at once.
  if (i_cell.highlights.empty() && i_cell.paints.empty()) {
    x = piece(i_ink.font, i_area, ImVec2(x, y), i_ink.text, shown);
  } else {
    TextPieces::of(static_cast<uint32_t>(shown.size()), i_cell.highlights,
                   i_cell.paints, o_pieces);
    for (const TextPiece& part : o_pieces) {
      x = painted(i_ink, i_area, ImVec2(x, y), part,
                  shown.substr(part.span.offset, part.span.length));
    }
  }

  if (cut.cut) {
    // Dots in the look of a highlight or a paint say that one is among what
    // was cut off.
    const std::optional<TextPiece> hidden = TextPieces::hidden(
        static_cast<uint32_t>(shown.size()), i_cell.highlights, i_cell.paints);
    painted(i_ink, i_area, ImVec2(x, y), hidden.value_or(TextPiece{}),
            TextCut::DOTS);
  }
}

}  // namespace iv::ui
