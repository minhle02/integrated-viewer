#pragma once

#include <cstddef>
#include <string_view>

#include "iv/ui/Fonts.h"

namespace iv::ui {

// How much of a line of text fits in a width.
struct CutText {
  // Bytes of the text to draw, ending at the end of a character.
  size_t length = 0U;
  // Whether text was left out, and TextCut::DOTS is to follow.
  bool cut = false;
  // The width of the bytes to draw, without the dots.
  float width = 0.0F;
};

class TextCut {
 public:
  // The single character "…", as UTF-8.
  static constexpr const char* DOTS = "\xe2\x80\xa6";

  // What fits of UTF-8 text without line breaks, leaving room for the dots if
  // not all of it does. Only as much of the text is measured as fits, however
  // long it is. Needs a Dear ImGui context.
  static CutText fit(const FontRef& i_font, const std::string_view i_text,
                     const float i_width);

  // How many bytes of UTF-8 text fit without dots, ending at the end of a
  // character: one character at least. As fit, it measures only what fits.
  static size_t fitting(const FontRef& i_font, const std::string_view i_text,
                        const float i_width);
};

}  // namespace iv::ui
