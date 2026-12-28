#pragma once

#include <span>
#include <vector>

#include "iv/integrated/ui/Rail.h"
#include "iv/platform/BrowserNav.h"

namespace iv::apps {

// Turns the buttons that a site added into the buttons of the rail.
class RailButtons {
 public:
  // The name of the icon that stands for a name that is not Lucide's.
  static constexpr const char* UNKNOWN_ICON = "circle-help";

  // One rail button for each site button, in the same order. The icon is
  // Lucide's icon of that name, or UNKNOWN_ICON's if there is none.
  static std::vector<integrated::RailButton> of(
      std::span<const platform::NavButton> i_buttons);
};

}  // namespace iv::apps
