#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

#include "iv/ui/Fonts.h"
#include "iv/ui/RowStyle.h"

namespace iv::ui {

// A text on several lines, which end where LineBreak says.
class TextWrap {
 public:
  // Adds the lines of UTF-8 text without line breaks to o_lines: one at least,
  // and i_most at most. Whether text was left out, and TextCut::DOTS is to
  // follow the last line, which has room for them. Only as much of the text is
  // measured as is shown, however long it is. Needs a Dear ImGui context.
  static bool lines(const FontRef& i_font, const std::string_view i_text,
                    const float i_width, const uint32_t i_most,
                    std::vector<TextSpan>& o_lines);
};

}  // namespace iv::ui
