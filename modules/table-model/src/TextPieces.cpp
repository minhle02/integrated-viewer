#include "iv/ui/TextPieces.h"

#include <algorithm>
#include <ranges>

namespace iv::ui {
namespace {

uint64_t endOf(const TextSpan& i_span) {
  return uint64_t{i_span.offset} + i_span.length;
}

bool covers(const TextSpan& i_span, const uint32_t i_at) {
  return i_at >= i_span.offset && i_at < endOf(i_span);
}

// How the byte at i_at is drawn.
TextPiece at(const uint32_t i_at, const std::span<const TextSpan> i_hits,
             const std::span<const TextPaint> i_paints) {
  for (const TextPaint& paint : std::views::reverse(i_paints)) {
    if (covers(paint.span, i_at)) {
      return {{}, TEXT_PIECE_KIND_PAINT, paint.look};
    }
  }
  const bool hit = std::ranges::any_of(
      i_hits, [i_at](const TextSpan& i_span) { return covers(i_span, i_at); });
  return {{}, hit ? TEXT_PIECE_KIND_HIT : TEXT_PIECE_KIND_PLAIN, {}};
}

}  // namespace

void TextPieces::of(const uint32_t i_length,
                    const std::span<const TextSpan> i_hits,
                    const std::span<const TextPaint> i_paints,
                    std::vector<TextPiece>& o_pieces) {
  o_pieces.clear();
  // Where the next piece starts, and each place after it where the way of
  // drawing can change.
  uint32_t from = 0U;
  while (from < i_length) {
    uint64_t to = i_length;
    const auto edge = [from, &to](const TextSpan& i_span) {
      if (i_span.offset > from) {
        to = std::min<uint64_t>(to, i_span.offset);
      }
      if (endOf(i_span) > from) {
        to = std::min(to, endOf(i_span));
      }
    };
    std::ranges::for_each(i_hits, edge);
    std::ranges::for_each(i_paints, edge, &TextPaint::span);

    TextPiece piece = at(from, i_hits, i_paints);
    piece.span = {from, static_cast<uint32_t>(to) - from};
    if (!o_pieces.empty() && o_pieces.back().kind == piece.kind &&
        o_pieces.back().look == piece.look) {
      o_pieces.back().span.length += piece.span.length;
    } else {
      o_pieces.push_back(piece);
    }
    from = static_cast<uint32_t>(to);
  }
}

std::optional<TextPiece> TextPieces::hidden(
    const uint32_t i_shown, const std::span<const TextSpan> i_hits,
    const std::span<const TextPaint> i_paints) {
  const auto reaches = [i_shown](const TextSpan& i_span) {
    return i_span.length > 0U && endOf(i_span) > i_shown;
  };
  for (const TextPaint& paint : std::views::reverse(i_paints)) {
    if (reaches(paint.span)) {
      return TextPiece{{}, TEXT_PIECE_KIND_PAINT, paint.look};
    }
  }
  if (std::ranges::any_of(i_hits, reaches)) {
    return TextPiece{{}, TEXT_PIECE_KIND_HIT, {}};
  }
  return std::nullopt;
}

}  // namespace iv::ui
