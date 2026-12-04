#pragma once

#include <string_view>

#include "iv/ui/Look.h"

namespace iv::ui {

struct EmptyStateSpec {
  const char* id = "empty";
  std::string_view message = {};
  // A button under the message, if there is a label.
  std::string_view action = {};
  // A line under all that, such as another way to fill the view.
  std::string_view note = {};
};

// What a view shows when it has nothing, in the middle of the space left.
class EmptyState {
 public:
  // Whether the button was clicked.
  static bool draw(const EmptyStateSpec& i_spec, const Look& i_look);
};

}  // namespace iv::ui
