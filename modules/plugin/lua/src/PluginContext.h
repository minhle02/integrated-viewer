#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "iv/base/FuzzyMatch.h"
#include "iv/plugin/core/Asset.h"
#include "iv/plugin/core/Component.h"
#include "iv/plugin/core/CustomCanvas.h"
#include "iv/plugin/core/DeviceChannels.h"
#include "iv/plugin/core/Helpers.h"
#include "iv/plugin/core/LogAccess.h"
#include "iv/plugin/core/LogFields.h"
#include "iv/plugin/core/LogPaint.h"
#include "iv/plugin/core/OptionStore.h"
#include "iv/plugin/core/PluginLog.h"
#include "iv/plugin/core/Registry.h"

struct lua_State;

namespace iv::plugin {

class OverlayScene;
class TaskScheduler;
struct Task;

// What the bindings of one plugin's state need, kept in the extra space of the
// state. One for each plugin, and it outlives the state.
struct PluginContext {
  std::string name;
  std::string title;
  std::filesystem::path folder;
  // The Lua files of the manifest: require loads only these.
  std::vector<std::string> files;
  // What the site gave to the plugin, by name.
  std::map<std::string, std::string> arguments;

  // The allocator's count, and its limit.
  uint64_t memoryUsed = 0U;
  uint64_t memoryLimit = 0U;

  // The count hook runs every HOOK_STEP instructions: this many are left.
  int64_t hooksLeft = 0;
  int64_t hooksPerCall = 0;

  // The channels of the window. The host owns them, and they outlive the
  // plugin. None: the calls get "no device", or are dropped.
  const PluginChannels* channels = nullptr;
  // The canvas of the draw function of a Custom area: set around a call only.
  CustomCanvas* canvas = nullptr;
  // The plugin's number in the host: its fingers are index × FINGER_COUNT + 0
  // to 9 on each mirror, and its shapes are its own on the overlay.
  uint32_t index = 0U;
  // For each mirror, the fingers that are down, with their last point in
  // display pixels, and the keys that are down. They go up when the plugin
  // stops, and are forgotten when the mirror stops.
  struct FingerPoint {
    float x = 0.0F;
    float y = 0.0F;
  };
  struct HeldInput {
    std::map<uint32_t, FingerPoint> fingersDown;
    std::set<uint32_t> keysDown;
  };
  std::array<HeldInput, MIRROR_SLOT_MAX> held;

  // The overlay of all plugins on each mirror, where this one draws in its
  // slot. None: no overlay on that mirror, as when the plugin runs alone.
  std::array<OverlayScene*, MIRROR_SLOT_MAX> scenes{};
  // Registry references of the onInput and onResize of the overlay of a
  // mirror, or NO_REF.
  static constexpr int NO_REF = -2;  // LUA_NOREF
  struct OverlayRefs {
    int input = NO_REF;
    int resize = NO_REF;
  };
  std::array<OverlayRefs, MIRROR_SLOT_MAX> overlayRefs{};

  // The tasks of the plugin, and the clock that they use.
  TaskScheduler* scheduler = nullptr;
  std::function<std::chrono::steady_clock::time_point()> clock;
  // The task that runs now, if any, and what the count hook checks in it.
  Task* currentTask = nullptr;
  std::chrono::steady_clock::time_point sliceStart;
  std::chrono::steady_clock::time_point budgetEnd;
  std::chrono::nanoseconds taskTime{0};
  // The count hook made the task that runs yield, at the end of the budget.
  bool budgetYield = false;

  // The most commands of exec that wait at once.
  static constexpr size_t MOST_EXECS = 16U;

  // The most scans of the log that wait at once.
  static constexpr size_t MOST_SCANS = 4U;
  // The weak table from the answer of a scan to its LogMark, or NO_REF.
  int scanMarksRef = NO_REF;
  // What logcat.quickFilter works in, as scratchText.
  QuickTexts quickTexts;

  // The field of the log that the user is in, for the field listener.
  struct LogField {
    // None: the user is in no field that the plugin listens to.
    std::optional<LogFieldText> text;
    // Counts the changes of text. A `field` of Lua has the one it was made for.
    uint64_t revision = 0U;
    // The task of onEdit for this revision.
    std::optional<uint64_t> editTask;
    // The pause in typing does not apply this revision.
    bool isHeld = false;
    // What the plugin shows, and what a call of showSuggestions reads into.
    LogFieldRows rows;
    LogFieldRows draft;
    // What onPicked made of the text, until the window takes it.
    std::optional<LogFieldEdit> edit;
  };
  LogField logField;

  // The sources of logs that the plugin added, each with the references of its
  // functions, or NO_REF. They go when it stops.
  struct LogSourceRefs {
    int closed = NO_REF;
    int save = NO_REF;
  };
  std::map<uint64_t, LogSourceRefs> logSources;

  // The streams that the plugin opened, its helpers too. They close when it
  // stops.
  std::vector<std::weak_ptr<DeviceStream>> streams;
  // The connect function of each registry.helperSources, in their order.
  std::array<std::vector<int>, HELPER_SOURCE_MAX> connectRefs;
  // The helper that serves each source now, which connect gave. One helper can
  // be there twice.
  std::array<std::shared_ptr<DeviceStream>, HELPER_SOURCE_MAX> sourceHelpers;
  // The helpers that the window gives. None: none.
  const PluginHelpers* helpers = nullptr;
  // The helpers of the plugin: their error lines go to the log.
  std::vector<std::weak_ptr<DeviceStream>> helperStreams;
  // A text that a binding pushes, such as the bytes of a stream or a reason of
  // the device. It is not a local of the binding: an error of memory in the
  // push jumps over the binding's frame.
  std::string scratchText;

  // Where the declared files of the plugin come from, and their paths. No
  // source: each one is not found.
  AssetSource* assets = nullptr;
  std::vector<std::string> assetNames;

  // The entry point runs: the register calls work.
  bool loading = false;
  // The owner of the tasks that task.spawn makes outside a task, such as in
  // the draw function of a card's Custom area. See TaskScheduler.
  uint8_t callOwner = 0U;

  // What the entry point registered.
  Registry registry;
  // Where the values of the options are kept. The host owns it.
  OptionStore* optionStore = nullptr;
  // The function of options.onChanged, or NO_REF.
  int changedRef = NO_REF;
  // The function of plugin.onStart until it runs, or NO_REF.
  int startRef = NO_REF;
  // plugin.onStart was called since the load.
  bool hasStart = false;
  // The function of config.onChanged, or NO_REF.
  int configRef = NO_REF;
  // The configuration that config.onChanged saw last. None before the first.
  std::optional<std::string> configSeen;
  // Where the values of storage are kept. The host owns it.
  OptionStore* storage = nullptr;
  // print, the load, and the errors and warnings of the plugin.
  PluginLog log;

  // The build function of registerMirrorPluginCard, or NO_REF.
  int cardBuildRef = NO_REF;
  // The tree of the card of each mirror, while that mirror runs.
  std::array<std::shared_ptr<Component>, MIRROR_SLOT_MAX> cards;

  // A rail page of registerRailPage, in the order of the registry.
  struct PageState {
    // Its tree, from the first show on. Empty before.
    std::shared_ptr<Component> root;
    // The page that build, onShow and onHide get, or NO_REF.
    int handleRef = NO_REF;
    bool shown = false;
  };
  std::vector<PageState> pages;
  // The page that plugin.showRailPage asked for, until the window takes it.
  std::optional<std::string> wantedPage;
  // The panel of registerLogcatPanel. It is shown while its section is open.
  PageState logcatPanel;
  // Its number, beside the indices of pages.
  static constexpr size_t LOGCAT_PANEL = std::numeric_limits<size_t>::max();
  PageState& pageAt(const size_t i_page) {
    return i_page == LOGCAT_PANEL ? logcatPanel : pages.at(i_page);
  }
  const PageState& pageAt(const size_t i_page) const {
    return i_page == LOGCAT_PANEL ? logcatPanel : pages.at(i_page);
  }

  // The tables that the painters get, made once for each version of what is
  // applied: the view of each panel, and the active search. Or NO_REF.
  std::array<int, LOG_PANEL_MAX> logViewRefs{NO_REF, NO_REF};
  int logSearchRef = NO_REF;
  uint64_t logVersion = 0U;
  // What find and matches work in. It is not a local of the binding, as
  // scratchText.
  std::vector<LogMatch> logMatches;
  // What fuzzy.match works in, for the same reason.
  std::vector<std::string_view> fuzzyNames;
  std::vector<base::FuzzyHit> fuzzyHits;
  // Rises when this plugin's paints may have changed.
  uint64_t paintEpoch = 0U;

  // The weak table from a component to its userdata.
  int boxesRef = NO_REF;
  // Registry references of the tables that are given to functions.
  int uiRef = -1;
  std::array<int, MIRROR_SLOT_MAX> scrcpyRefs{-1, -1};
};

}  // namespace iv::plugin
