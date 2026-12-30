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

// The top of a line of text in the middle of an area.
float topOf(const FontRef& i_font, const Rect& i_area) {
  return i_area.min.y + (i_area.max.y - i_area.min.y - i_font.size) / 2.0F;
}

// Draws a part of a cell's text on one line, and gives where it ends. The
// pieces are those of the whole text, or none for a plain one.
float line(const CellInk& i_ink, const Rect& i_area, const ImVec2& i_at,
           const std::string_view i_text, const TextSpan& i_part,
           const std::span<const TextPiece> i_pieces) {
  if (i_pieces.empty()) {
    return piece(i_ink.font, i_area, i_at, i_ink.text,
                 i_text.substr(i_part.offset, i_part.length));
  }
  const uint32_t end = i_part.offset + i_part.length;
  float x = i_at.x;
  for (const TextPiece& each : i_pieces) {
    const uint32_t from = std::max(each.span.offset, i_part.offset);
    const uint32_t to = std::min(each.span.offset + each.span.length, end);
    if (from < to) {
      x = painted(i_ink, i_area, ImVec2(x, i_at.y), each,
                  i_text.substr(from, to - from));
    }
  }
  return x;
}

// The pieces of the first i_shown bytes of a cell. None for a plain cell, as
// most are, which is drawn at once.
void piecesOf(const TableCell& i_cell, const uint32_t i_shown,
              std::vector<TextPiece>& o_pieces) {
  o_pieces.clear();
  if (!i_cell.highlights.empty() || !i_cell.paints.empty()) {
    TextPieces::of(i_shown, i_cell.highlights, i_cell.paints, o_pieces);
  }
}

// Dots in the look of a highlight or a paint say that one is among what was cut
// off, after the first i_shown bytes.
void dots(const CellInk& i_ink, const Rect& i_area, const ImVec2& i_at,
          const TableCell& i_cell, const uint32_t i_shown) {
  const std::optional<TextPiece> hidden =
      TextPieces::hidden(i_shown, i_cell.highlights, i_cell.paints);
  painted(i_ink, i_area, i_at, hidden.value_or(TextPiece{}), TextCut::DOTS);
}

}  // namespace

void CellLine::draw(const CellInk& i_ink, const Rect& i_area,
                    const TableCell& i_cell, const TextAlign i_align,
                    std::vector<TextPiece>& o_pieces) {
  const CutText cut =
      TextCut::fit(i_ink.font, i_cell.text, i_area.max.x - i_area.min.x);
  const TextSpan shown{0U, static_cast<uint32_t>(cut.length)};
  float x = i_area.min.x;
  if (i_align == TEXT_ALIGN_RIGHT) {
    const float width =
        cut.width + (cut.cut ? widthOf(i_ink.font, TextCut::DOTS) : 0.0F);
    x = std::max(i_area.min.x, i_area.max.x - width);
  }
  const float y = topOf(i_ink.font, i_area);
  piecesOf(i_cell, shown.length, o_pieces);
  x = line(i_ink, i_area, ImVec2(x, y), i_cell.text, shown, o_pieces);
  if (cut.cut) {
    dots(i_ink, i_area, ImVec2(x, y), i_cell, shown.length);
  }
}

void CellLine::drawLines(const CellInk& i_ink, const Rect& i_area,
                         const TableCell& i_cell,
                         const std::span<const TextSpan> i_lines,
                         const bool i_cut, const float i_step,
                         std::vector<TextPiece>& o_pieces) {
  if (i_lines.empty()) {
    return;
  }
  const uint32_t shown = i_lines.back().offset + i_lines.back().length;
  piecesOf(i_cell, shown, o_pieces);
  Rect area = i_area;
  float x = area.min.x;
  for (size_t index = 0U; index < i_lines.size(); ++index) {
    if (index > 0U) {
      area.min.y += i_step;
      area.max.y += i_step;
    }
    x = line(i_ink, area, ImVec2(area.min.x, topOf(i_ink.font, area)),
             i_cell.text, i_lines[index], o_pieces);
  }
  if (i_cut) {
    dots(i_ink, area, ImVec2(x, topOf(i_ink.font, area)), i_cell, shown);
  }
}

}  // namespace iv::ui
