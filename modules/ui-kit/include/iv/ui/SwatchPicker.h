#pragma once

#include <optional>

#include "iv/ui/Look.h"

namespace iv::ui {

struct SwatchPickerSpec {
  const char* id = "colors";
  // Nothing chosen, as for a filter that gives no color.
  std::optional<MarkColor> chosen = {};
};

// The marks as squares of color, to choose a filter's.
class SwatchPicker {
 public:
  // The color clicked, if one was.
  static std::optional<MarkColor> draw(const SwatchPickerSpec& i_spec,
                                       const Look& i_look);
};

}  // namespace iv::ui
