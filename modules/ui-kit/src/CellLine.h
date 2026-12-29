#pragma once

// Private to the kit: a line of text with highlights and paints, as a table
// and PaintedText draw it.

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "Draw.h"
#include "iv/ui/TableSource.h"
#include "iv/ui/TextPieces.h"

namespace iv::ui {

struct CellInk {
  FontRef font;
  uint32_t text = 0U;
  uint32_t hit = 0U;
  uint32_t hitText = 0U;
  // What goes behind a paint that colors the text only, on a row whose own
  // background would not let it be read.
  std::optional<uint32_t> under = std::nullopt;
};

class CellLine {
 public:
  // One line of text in an area: cut with "…" if it does not fit, highlighted
  // and painted. o_pieces is room to work in, kept from line to line.
  static void draw(const CellInk& i_ink, const Rect& i_area,
                   const TableCell& i_cell, const TextAlign i_align,
                   std::vector<TextPiece>& o_pieces);

  // The same on several lines, from the left. i_area is that of the first. Each
  // other is i_step under the one before. i_lines are parts of the text, in
  // order, and i_cut says that text was left out after the last of them.
  static void drawLines(const CellInk& i_ink, const Rect& i_area,
                        const TableCell& i_cell,
                        const std::span<const TextSpan> i_lines,
                        const bool i_cut, const float i_step,
                        std::vector<TextPiece>& o_pieces);
};

}  // namespace iv::ui
