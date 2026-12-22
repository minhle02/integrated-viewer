#pragma once

#include <string_view>

#include "iv/ui/Look.h"

namespace iv::ui {

struct SelectableTextSpec {
  const char* id = "text";
  std::string_view text = {};
  // In the log's font.
  bool monospace = false;
  // In logical units. 0 takes the width there is.
  float width = 0.0F;
};

// Text that the user can select and copy, but not change. A drag or a
// double-click selects. Ctrl+C (⌘C on macOS) copies the selection. A
// right-click opens a menu with Copy, which copies the selection, or all of the
// text when nothing is selected. The text goes on as many lines as it takes in
// its width. The first line is as high as a control, so the text is level with
// a label beside it.
class SelectableText {
 public:
  static void draw(const SelectableTextSpec& i_spec, const Look& i_look);

  // The width that shows the text on one line. Needs a Dear ImGui context.
  static float width(const SelectableTextSpec& i_spec, const Look& i_look);
};

}  // namespace iv::ui
