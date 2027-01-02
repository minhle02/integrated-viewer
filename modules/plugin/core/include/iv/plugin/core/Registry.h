#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "iv/options/OptionSpec.h"
#include "iv/plugin/core/Action.h"
#include "iv/plugin/core/LogFields.h"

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

// What a helper can serve for the app.
enum HelperSource : uint8_t {
  HELPER_SOURCE_ADB = 0,  // from plugin.registerAdbSource
  HELPER_SOURCE_MIRROR,   // from plugin.registerMirrorSource
  HELPER_SOURCE_MAX,
};

// A source of one of these, whose connect gives the helper.
struct HelperSourceSpec {
  std::string id;     // unique in the plugin
  std::string title;  // the choice on the settings page
  // Of a mirror source: the id of the ADB source of the plugin that the app
  // picks with it. Empty: none.
  std::string adbSource;
};

// The section of the plugin in the tab Plugins of the Logcat page, from
// plugin.registerLogcatPanel. It has the title of the plugin.
struct LogcatPanelSpec {
  FunctionRef build;  // when it opens for the first time
  std::optional<FunctionRef> onOpen;
};

struct Registry {
  // In the order of the calls: the settings page shows them so.
  std::vector<options::OptionSpec> options;
  // In the order of the calls: the rail shows them so.
  std::vector<RailPageSpec> railPages;
  // By HelperSource, in the order of the calls: the settings page shows them
  // so.
  std::array<std::vector<HelperSourceSpec>, HELPER_SOURCE_MAX> helperSources;
  // From plugin.registerLogcatPainter and registerLogcatQueryPainter.
  std::optional<FunctionRef> logPainter;
  std::optional<FunctionRef> logQueryPainter;
  // From plugin.registerLogcatFieldListener.
  std::optional<LogFieldListener> logFieldListener;
  // From plugin.registerLogcatPanel.
  std::optional<LogcatPanelSpec> logcatPanel;
};

}  // namespace iv::plugin
