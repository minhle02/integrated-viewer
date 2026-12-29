#pragma once

#include <cstddef>
#include <string_view>

namespace iv::ui {

// Where a long text goes on to its next line.
class LineBreak {
 public:
  // The end of the line that starts at i_from. i_fit is the end of what fits in
  // the width: past i_from, between two characters, and before the end of the
  // text.
  //
  // It is after the last space, else after the last separator, else i_fit. A
  // space or a separator counts only in the second half of the line, so that no
  // line is left almost empty. A line never ends between two digits, as in
  // "21.5", or between two separators, as in "://". Spaces at the end of a line
  // belong to it, also past i_fit.
  static size_t end(const std::string_view i_text, const size_t i_from,
                    const size_t i_fit);
};

}  // namespace iv::ui
