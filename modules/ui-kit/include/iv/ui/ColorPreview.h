#pragma once

#include <optional>
#include <string_view>

#include "iv/ui/Look.h"
#include "iv/ui/UserColor.h"

namespace iv::ui {

struct ColorPreviewSpec {
  const char* id = "preview";
  // None: a plain line.
  std::optional<UserLook> look = {};
  std::string_view text = "Text";
};

// A small box on the background of the log, with a word as a line in this
// look would show it: in the color, or highlighted.
class ColorPreview {
 public:
  static float width(const ColorPreviewSpec& i_spec, const Look& i_look);
  static void draw(const ColorPreviewSpec& i_spec, const Look& i_look);
};

}  // namespace iv::ui
