#include "iv/ui/TextCut.h"

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cstdint>
#include <memory>

namespace iv::ui {
namespace {

// Dear ImGui stops at a character that reaches the width, so text that fits
// exactly needs this much more to count as fitting. Far less than a pixel.
constexpr float EXACT = 0.001F;

// The bytes of the first character. Text that is not UTF-8 gives 4 at most.
size_t firstCharacter(const std::string_view i_text) {
  constexpr size_t MOST = 4U;
  size_t length = std::min<size_t>(1U, i_text.size());
  while (length < std::min(MOST, i_text.size()) &&
         (static_cast<uint8_t>(i_text[length]) & 0xC0U) == 0x80U) {
    ++length;
  }
  return length;
}

}  // namespace

CutText TextCut::fit(const FontRef& i_font, const std::string_view i_text,
                     const float i_width) {
  if (i_text.empty()) {
    return {};
  }
  if (i_width <= 0.0F) {
    return {0U, true, 0.0F};
  }
  // Dear ImGui takes the text from its start to just past its end, and says
  // where it stopped, which is always between characters.
  const char* const begin = std::to_address(i_text.begin());
  const char* const end = std::to_address(i_text.end());
  const char* stop = end;
  const float whole =
      i_font.font
          ->CalcTextSizeA(i_font.size, i_width + EXACT, 0.0F, begin, end, &stop)
          .x;
  if (stop == end) {
    return {i_text.size(), false, whole};
  }
  const float dots =
      i_font.font->CalcTextSizeA(i_font.size, FLT_MAX, 0.0F, DOTS).x;
  if (i_width <= dots) {
    return {0U, true, 0.0F};
  }
  const float width =
      i_font.font
          ->CalcTextSizeA(i_font.size, i_width - dots, 0.0F, begin, end, &stop)
          .x;
  return {static_cast<size_t>(stop - begin), true, width};
}

size_t TextCut::fitting(const FontRef& i_font, const std::string_view i_text,
                        const float i_width) {
  if (i_text.empty()) {
    return 0U;
  }
  const char* const begin = std::to_address(i_text.begin());
  const char* const end = std::to_address(i_text.end());
  const char* stop = begin;
  if (i_width > 0.0F) {
    i_font.font->CalcTextSizeA(i_font.size, i_width + EXACT, 0.0F, begin, end,
                               &stop);
  }
  return std::max(static_cast<size_t>(stop - begin), firstCharacter(i_text));
}

}  // namespace iv::ui
