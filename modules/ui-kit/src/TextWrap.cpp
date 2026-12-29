#include "iv/ui/TextWrap.h"

#include "iv/ui/LineBreak.h"
#include "iv/ui/TextCut.h"

namespace iv::ui {
namespace {

TextSpan spanOf(const size_t i_from, const size_t i_length) {
  return {static_cast<uint32_t>(i_from), static_cast<uint32_t>(i_length)};
}

}  // namespace

bool TextWrap::lines(const FontRef& i_font, const std::string_view i_text,
                     const float i_width, const uint32_t i_most,
                     std::vector<TextSpan>& o_lines) {
  size_t from = 0U;
  for (uint32_t line = 1U; line < i_most; ++line) {
    const size_t fit =
        from + TextCut::fitting(i_font, i_text.substr(from), i_width);
    if (fit >= i_text.size()) {
      o_lines.push_back(spanOf(from, i_text.size() - from));
      return false;
    }
    const size_t end = LineBreak::end(i_text, from, fit);
    o_lines.push_back(spanOf(from, end - from));
    from = end;
    if (from == i_text.size()) {
      return false;  // it ends with spaces, which need no line
    }
  }
  const CutText last = TextCut::fit(i_font, i_text.substr(from), i_width);
  o_lines.push_back(spanOf(from, last.length));
  return last.cut;
}

}  // namespace iv::ui
