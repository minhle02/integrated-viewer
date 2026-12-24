#pragma once

#include <cstdint>
#include <string_view>

#include "iv/ui/Look.h"

namespace iv::ui {

enum TextKind : uint8_t {
  TEXT_KIND_NORMAL = 0,
  // Secondary, such as a label or a note.
  TEXT_KIND_DIM,
  // What has gone wrong.
  TEXT_KIND_ERROR,
  // The title of a section.
  TEXT_KIND_HEADER,
  TEXT_KIND_MAX,
};

struct TextSpec {
  std::string_view text = {};
  TextKind kind = TEXT_KIND_NORMAL;
  // In the log's font.
  bool monospace = false;
  // On as many lines as it takes, in the width there is. Otherwise one line,
  // as high as a control, cut with "…" if it does not fit.
  bool wrap = false;
  // Kept this far from the left of where it starts, and from the right.
  float margin = 0.0F;
  // One line no wider than this. 0: the room there is.
  float width = 0.0F;
};

// Words in a view, in the theme's colors and fonts.
class Text {
 public:
  static void draw(const TextSpec& i_spec, const Look& i_look);

  // The width of one line of it.
  static float width(const TextSpec& i_spec, const Look& i_look);
};

}  // namespace iv::ui
