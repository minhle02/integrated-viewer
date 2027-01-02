#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>

#include "iv/mvu/Dispatch.h"
#include "iv/options/OptionCatalog.h"
#include "iv/plugin/core/PluginLog.h"
#include "iv/settingspage/app/SettingsPageMsg.h"
#include "iv/settingspage/app/SettingsPageState.h"
#include "iv/ui/Look.h"

namespace iv::settingspage {

enum PluginRowState : uint8_t {
  PLUGIN_ROW_STATE_RUNNING = 0,
  PLUGIN_ROW_STATE_OFF,     // the user turned it off
  PLUGIN_ROW_STATE_FAILED,  // it has an error
  PLUGIN_ROW_STATE_MAX,
};

// One plugin in the list of Extensions.
struct PluginRow {
  std::string name;
  std::string title;
  std::string where;  // the folder that it came from
  PluginRowState state = PLUGIN_ROW_STATE_RUNNING;
  std::string error;  // of a plugin that failed: with its file and line
  // Its log. It must live while the view draws.
  const plugin::PluginLog* log = nullptr;
};

// What the page shows in a frame. The app owns the parts and the rows.
struct SettingsPageInput {
  const SettingsPageState& state;
  // The parts of the app come first, then those of the plugins.
  std::span<const options::OptionPart> parts;
  size_t appParts = 0U;
  std::span<const PluginRow> plugins;
  // Whether the page has the Configuration section, after the parts of the
  // app.
  bool configuration = false;
};

// What the view keeps between frames, and nothing else does: the field that
// has the keyboard and its text, the part to scroll to and the part that the
// tree marks, and where the parts and the options were.
struct SettingsPageMemory {
  std::optional<options::OptionId> editing;
  std::string draft;
  std::optional<std::string> scrollTo;
  // The part that the user clicked in the tree. It keeps the mark until the
  // list scrolls, as a part near the end cannot come to the top of the list.
  std::optional<std::string> picked;
  // The part that the tree marked in the last frame.
  std::string marked;
  // The scroll of the list in the last frame, and whether a click in the tree
  // changes it in the next one.
  float listScroll = 0.0F;
  bool jumping = false;
  // The top of each part in the list, as the last frame drew it.
  std::map<std::string, float> partTops;
  // The height of each option, as the last frame drew it.
  std::map<options::OptionId, float> optionHeights;
  // The count of lines of the open log, when it was last drawn.
  uint64_t logLines = 0U;
};

// What the user asked for in the Configuration section, which only the app can
// do.
enum ConfigurationRequest : uint8_t {
  CONFIGURATION_REQUEST_EXPORT = 0,
  CONFIGURATION_REQUEST_IMPORT,
  CONFIGURATION_REQUEST_MAX,
};

// The settings page, as the mockup docs/ui-mockup/plugin-platform shows it. It
// fills the current Dear ImGui area. The search shows its result in the same
// frame.
class SettingsPageView {
 public:
  static std::optional<ConfigurationRequest> draw(
      const SettingsPageInput& i_input, const ui::Look& i_look,
      SettingsPageMemory& o_memory,
      const mvu::Dispatch<SettingsPageMsg>& i_dispatch);
};

}  // namespace iv::settingspage
