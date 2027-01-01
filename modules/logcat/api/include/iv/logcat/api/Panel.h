#pragma once

#include <cstdint>

#include "iv/logcat/core/Filter.h"

namespace iv::logcat {

// The lists of rows the engine keeps for the app. Each shows the lines that
// pass the layers up to its own top layer.
enum Panel : uint8_t {
  PANEL_LOG = 0,  // the lines that pass the layers up to the quick filter
  PANEL_SEARCH,   // those that pass the search too: the search results
  PANEL_MAX,
};

class Panels {
 public:
  // The highest layer a line must pass to be in the panel.
  static constexpr Layer topLayer(const Panel i_panel) {
    return i_panel == PANEL_LOG ? LAYER_QUICK : LAYER_SEARCH;
  }
};

}  // namespace iv::logcat
