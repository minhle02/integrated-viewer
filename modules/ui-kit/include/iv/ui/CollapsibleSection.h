#pragma once

#include <string_view>

#include "iv/ui/Look.h"

namespace iv::ui {

struct CollapsibleSectionSpec {
  const char* id = "section";
  std::string_view title = {};
  // Whether what is under the title shows. The arrow points to it.
  bool open = false;
  // At the right end, such as that something is wrong.
  std::string_view note = {};
  bool wrong = false;  // the note stands out
};

// The title of a part of a panel that opens and closes. It takes the width
// there is. The caller draws what is under it, while it is open.
class CollapsibleSection {
 public:
  // Whether the title was clicked: the section is to open, or to close.
  static bool header(const CollapsibleSectionSpec& i_spec, const Look& i_look);
};

}  // namespace iv::ui
