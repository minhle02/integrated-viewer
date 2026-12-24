#pragma once

#include <optional>
#include <string_view>

#include "iv/ui/Look.h"
#include "iv/ui/MarkColor.h"

namespace iv::ui {

struct SelectableTextSpec {
  const char* id = "text";
  std::string_view text = {};
  // In the log's font.
  bool monospace = false;
  // In logical units. 0 takes the width there is.
  float width = 0.0F;
  // On one line, as wide as width: a drag past an end scrolls the text. When
  // the text is wider, a tooltip shows all of it.
  bool oneLine = false;
  // In the strong font: Inter SemiBold, or JetBrains Mono Bold.
  bool strong = false;
  // In the color of this mark of the theme. Empty: the color of text.
  std::optional<MarkColor> mark = std::nullopt;
};

// Text that the user can select and copy, but not change. A drag or a
// double-click selects. Ctrl+C (⌘C on macOS) copies the selection. A
// right-click opens a menu with Copy, which copies the selection, or all of the
// text when nothing is selected. The text goes on as many lines as it takes in
// its width. The first line is as high as a control, so the text is level with
// a label beside it. With oneLine, the text stays on one line.
class SelectableText {
 public:
  static void draw(const SelectableTextSpec& i_spec, const Look& i_look);

  // The width that shows the text on one line. Needs a Dear ImGui context.
  static float width(const SelectableTextSpec& i_spec, const Look& i_look);
};

}  // namespace iv::ui
