#pragma once

#include <functional>
#include <string_view>

#include "iv/ui/Look.h"

namespace iv::ui {

struct FieldButtonSpec {
  const char* id = "field-button";
  std::string_view icon = {};
  // The value, in short. Empty: there is none, and the hint shows, dim.
  std::string_view value = {};
  std::string_view hint = {};
  std::string_view tooltip = {};
  // Marked wrong, as a text field is.
  bool wrong = false;
  // Only the icon, where there is no room for more. The value shows in its
  // color, and is cleared in the panel.
  bool iconOnly = false;
};

struct FieldButtonResult {
  bool isOpen = false;     // the panel stays open after this frame
  bool isOpened = false;   // it was asked to open in this frame
  bool isCleared = false;  // the ✕ beside a value was clicked
};

// A button that looks like the text fields beside it, for a value that is
// entered in a panel under it. It has the color of the focus only while the
// panel is open. Call it every frame from the same place.
class FieldButton {
 public:
  static float width(const FieldButtonSpec& i_spec, const Look& i_look);

  // i_content draws what is in the panel. A click outside it or Escape closes
  // the panel.
  static FieldButtonResult draw(const FieldButtonSpec& i_spec,
                                const Look& i_look,
                                const std::function<void()>& i_content);
};

}  // namespace iv::ui
