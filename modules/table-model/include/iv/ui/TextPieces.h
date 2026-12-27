#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "iv/ui/RowStyle.h"

namespace iv::ui {

enum TextPieceKind : uint8_t {
  TEXT_PIECE_KIND_PLAIN = 0,
  TEXT_PIECE_KIND_HIT,    // highlighted, such as what a search found
  TEXT_PIECE_KIND_PAINT,  // in a look of its own
  TEXT_PIECE_KIND_MAX,
};

// A part of a cell's text that is drawn in one way.
struct TextPiece {
  TextSpan span;
  TextPieceKind kind = TEXT_PIECE_KIND_PLAIN;
  UserLook look;  // of TEXT_PIECE_KIND_PAINT
};

// Which color each character of a text takes, when highlights and paints lie
// over each other: a paint is over a highlight, and a later paint is over an
// earlier one.
class TextPieces {
 public:
  // Replaces o_pieces with pieces that cover the i_length bytes of a text, in
  // order, none over another, and no two that follow each other alike. Spans
  // are cut to the text.
  static void of(const uint32_t i_length,
                 const std::span<const TextSpan> i_hits,
                 const std::span<const TextPaint> i_paints,
                 std::vector<TextPiece>& o_pieces);

  // What the dots of a text that is cut at i_shown bytes say of the part that
  // is not shown: the last paint that reaches into it, else a highlight that
  // does, else nothing.
  static std::optional<TextPiece> hidden(
      const uint32_t i_shown, const std::span<const TextSpan> i_hits,
      const std::span<const TextPaint> i_paints);
};

}  // namespace iv::ui
