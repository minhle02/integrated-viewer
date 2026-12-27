#pragma once

#include <span>
#include <string_view>

#include "iv/ui/Look.h"
#include "iv/ui/RowStyle.h"

namespace iv::ui {

struct PaintedTextSpec {
  const char* id = "painted";
  std::string_view text;  // UTF-8
  // Parts in looks of their own. A later one is over an earlier one.
  std::span<const TextPaint> paints;
  // The most it takes. A shorter text takes less.
  float width = 160.0F;
};

class PaintedText {
 public:
  // One line of monospace text in a box, painted, cut with "…" if it does not
  // fit. The tooltip has all of it.
  static void draw(const PaintedTextSpec& i_spec, const Look& i_look);
};

}  // namespace iv::ui
