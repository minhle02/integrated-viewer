#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <string>
#include <vector>

#include "iv/ui/TextPieces.h"

namespace iv::ui {
namespace {

constexpr UserLook RED{{USER_HUE_RED, USER_SHADE_TRUE},
                       USER_COLOR_STYLE_HIGHLIGHT};
constexpr UserLook BLUE{{USER_HUE_BLUE, USER_SHADE_TRUE},
                        USER_COLOR_STYLE_TEXT};

// One letter for each byte: '.' plain, 'h' a highlight, 'r' and 'b' a paint.
std::string drawn(const uint32_t i_length, const std::vector<TextSpan>& i_hits,
                  const std::vector<TextPaint>& i_paints) {
  std::vector<TextPiece> pieces;
  TextPieces::of(i_length, i_hits, i_paints, pieces);
  std::string out;
  for (const TextPiece& piece : pieces) {
    CHECK(piece.span.offset == out.size());
    char letter = piece.kind == TEXT_PIECE_KIND_HIT ? 'h' : '.';
    if (piece.kind == TEXT_PIECE_KIND_PAINT) {
      letter = piece.look == RED ? 'r' : 'b';
    }
    out.append(piece.span.length, letter);
  }
  return out;
}

size_t pieceCount(const uint32_t i_length, const std::vector<TextSpan>& i_hits,
                  const std::vector<TextPaint>& i_paints) {
  std::vector<TextPiece> pieces;
  TextPieces::of(i_length, i_hits, i_paints, pieces);
  return pieces.size();
}

TEST_CASE("A text with nothing over it is one plain piece", "[TextPieces]") {
  CHECK(drawn(4U, {}, {}) == "....");
  CHECK(pieceCount(4U, {}, {}) == 1U);
  CHECK(pieceCount(0U, {{0U, 2U}}, {{{0U, 2U}, RED}}) == 0U);
}

TEST_CASE("A paint is over a highlight", "[TextPieces]") {
  CHECK(drawn(8U, {{1U, 4U}}, {{{3U, 3U}, RED}}) == ".hhrrr..");
}

TEST_CASE("A later paint is over an earlier one", "[TextPieces]") {
  CHECK(drawn(8U, {}, {{{0U, 8U}, RED}, {{2U, 3U}, BLUE}}) == "rrbbbrrr");
  CHECK(drawn(8U, {}, {{{2U, 3U}, BLUE}, {{0U, 8U}, RED}}) == "rrrrrrrr");
}

TEST_CASE("Spans are cut to the text, and empty ones do nothing",
          "[TextPieces]") {
  CHECK(drawn(4U, {{2U, 9U}}, {{{9U, 2U}, RED}, {{1U, 0U}, BLUE}}) == "..hh");
  CHECK(drawn(4U, {}, {{{3U, UINT32_MAX}, RED}}) == "...r");
}

TEST_CASE("Pieces that are drawn alike are joined", "[TextPieces]") {
  CHECK(pieceCount(6U, {}, {{{1U, 2U}, RED}, {{3U, 2U}, RED}}) == 3U);
  CHECK(pieceCount(6U, {{1U, 2U}, {3U, 2U}}, {}) == 3U);
}

TEST_CASE("The dots say what was cut off", "[TextPieces]") {
  const std::vector<TextSpan> hits = {{6U, 2U}};
  const std::vector<TextPaint> paints = {{{4U, 4U}, BLUE}, {{9U, 1U}, RED}};

  const auto last = TextPieces::hidden(5U, hits, paints);
  REQUIRE(last);
  CHECK(last->kind == TEXT_PIECE_KIND_PAINT);
  CHECK(last->look == RED);
  const auto hit = TextPieces::hidden(5U, hits, {});
  REQUIRE(hit);
  CHECK(hit->kind == TEXT_PIECE_KIND_HIT);
  CHECK_FALSE(TextPieces::hidden(8U, hits, {}));
}

}  // namespace
}  // namespace iv::ui
