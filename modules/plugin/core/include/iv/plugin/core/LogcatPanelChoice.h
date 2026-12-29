#pragma once

#include <string>
#include <vector>

namespace iv::plugin {

// What the user chose in the tab of the logcat panels, as the app keeps it.
// Each list has names of plugins, sorted, each once. A name may be that of a
// plugin that is not there now.
struct LogcatPanelChoice {
  std::vector<std::string> hidden;  // not in the tab
  // The sections that the user opened, and those that they closed. A plugin
  // in neither was not touched yet.
  std::vector<std::string> open;
  std::vector<std::string> closed;

  bool operator==(const LogcatPanelChoice&) const = default;
};

}  // namespace iv::plugin
