#pragma once

#include <optional>
#include <string>
#include <vector>

#include "iv/options/OptionSpec.h"
#include "iv/plugin/core/Action.h"

namespace iv::plugin {

// What the entry point of a plugin registered.
// A page of the plugin on the rail, from plugin.registerRailPage.
struct RailPageSpec {
  std::string id;     // unique in the plugin
  std::string title;  // on the rail and at the top of the page
  std::string icon;   // the glyph, as UTF-8
  FunctionRef build;  // at the first show
  std::optional<FunctionRef> onShow;
  std::optional<FunctionRef> onHide;
};

// A remote source of ADB, from plugin.registerAdbSource.
struct AdbSourceSpec {
  std::string id;     // unique in the plugin
  std::string title;  // the choice on the settings page
};

struct Registry {
  // In the order of the calls: the settings page shows them so.
  std::vector<options::OptionSpec> options;
  // In the order of the calls: the rail shows them so.
  std::vector<RailPageSpec> railPages;
  // In the order of the calls: the settings page shows them so.
  std::vector<AdbSourceSpec> adbSources;
  // From plugin.registerLogcatPainter and registerLogcatQueryPainter.
  std::optional<FunctionRef> logPainter;
  std::optional<FunctionRef> logQueryPainter;
};

}  // namespace iv::plugin
