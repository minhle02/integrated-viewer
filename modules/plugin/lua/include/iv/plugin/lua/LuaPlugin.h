#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "iv/base/Error.h"
#include "iv/options/OptionSpec.h"
#include "iv/plugin/core/Action.h"
#include "iv/plugin/core/Asset.h"
#include "iv/plugin/core/Component.h"
#include "iv/plugin/core/ConfigAccess.h"
#include "iv/plugin/core/CustomCanvas.h"
#include "iv/plugin/core/DeviceChannels.h"
#include "iv/plugin/core/Helpers.h"
#include "iv/plugin/core/LogAccess.h"
#include "iv/plugin/core/LogFields.h"
#include "iv/plugin/core/LogPaint.h"
#include "iv/plugin/core/LogSources.h"
#include "iv/plugin/core/Manifest.h"
#include "iv/plugin/core/OptionStore.h"
#include "iv/plugin/core/OverlayScene.h"
#include "iv/plugin/core/PluginLog.h"
#include "iv/plugin/core/Registry.h"

namespace iv::plugin {

using TimePoint = std::chrono::steady_clock::time_point;

struct Limits {
  // The memory that the plugin's Lua state may hold, in bytes. The largest
  // answer of a scan of the log takes about 20 MB, and a plugin holds the one
  // from before while it reads the next.
  uint64_t memoryBytes = uint64_t{64} << 20U;
  // The Lua instructions of one call that is not a task. A load is one call.
  uint32_t instructions = 1000000U;
  // The tasks that may live at once.
  uint32_t tasks = 64U;
  // The Lua time of a task with no wait of its own.
  std::chrono::milliseconds taskTime{5000};
  // The time of one run of a handler that starts at an event, before it waits
  // for the next frame.
  std::chrono::milliseconds slice{4};
  // The clock of the tasks. Empty: the steady clock.
  std::function<TimePoint()> clock;
};

// Where a plugin is in its host. What it points to must outlive the plugin.
struct PluginPlace {
  // The plugin's number in the host: it sets its fingers on each mirror and
  // its shapes on each overlay.
  uint32_t index = 0U;
  // The overlay of each mirror. None: no overlay on that mirror.
  std::array<OverlayScene*, MIRROR_SLOT_MAX> scenes{};
  // Where its declared files come from. None: each one is not found.
  AssetSource* assets = nullptr;
  // The channels of the window. None: the device calls get "no device".
  const PluginChannels* channels = nullptr;
  // Where the values of its options are kept. None: options.set fails, and
  // options.get gives the defaults.
  OptionStore* options = nullptr;
  // The helpers of the window. None: a spawn gives "failed".
  const PluginHelpers* helpers = nullptr;
  // Where the values of its storage are kept. None: storage.set fails, and
  // storage.get gives nil.
  OptionStore* storage = nullptr;
  // What the site gave to it: plugin.args.
  std::map<std::string, std::string> arguments{};
};

// One plugin: its Lua state, what its entry point registered, the tree of the
// card of each mirror that runs, or its error. Used on the UI thread only.
//
// A plugin that fails is off: it keeps its error, and its Lua state is gone, so
// no function of it runs again. Its trees stay as data, for the parts that
// are held to be released by their short forms.
class LuaPlugin {
 public:
  // Reads the manifest's entry point in i_folder and runs it. Never fails: a
  // plugin that does not load has its error.
  static std::unique_ptr<LuaPlugin> load(const Manifest& i_manifest,
                                         const std::filesystem::path& i_folder,
                                         const Limits& i_limits,
                                         const PluginPlace& i_place = {});

  // A plugin that could not even start, as its manifest is wrong: only its
  // error.
  static std::unique_ptr<LuaPlugin> broken(
      const Manifest& i_manifest, const std::filesystem::path& i_folder,
      base::Error i_error);

  // A plugin that the user turned off: it is listed, but nothing of it runs.
  // It has no error.
  static std::unique_ptr<LuaPlugin> off(const Manifest& i_manifest,
                                        const std::filesystem::path& i_folder);

  LuaPlugin(const LuaPlugin&) = delete;
  LuaPlugin& operator=(const LuaPlugin&) = delete;
  ~LuaPlugin();

  const Manifest& manifest() const;
  // Set: the plugin is off. The first line is the message, with its file and
  // line. The rest, if any, is the traceback.
  const std::optional<base::Error>& error() const;
  // The user turned the plugin off.
  bool isOff() const;
  // The folder that the plugin came from.
  const std::filesystem::path& folder() const;

  // What the entry point registered. Empty for a plugin that is off, or that
  // failed in its load.
  const Registry& registry() const;
  // The value of a registered option: the kept one if it fits, or the
  // default. None for a key that the plugin did not register.
  std::optional<options::OptionValue> option(std::string_view i_key) const;
  // Keeps a value of a registered option, as options.set does. The default
  // removes the key. The reason if the key is not registered, if the value
  // does not fit, or if the store did not keep it. onChanged does not run.
  std::expected<void, std::string> setOption(
      std::string_view i_key, const options::OptionValue& i_value);
  // The option goes back to its default: the key goes from the store.
  void resetOption(std::string_view i_key);
  // The user changed an option on the settings page: options.onChanged(key,
  // value) starts as a task of the plugin. Nothing if the plugin is off,
  // failed, or has no onChanged.
  void optionChanged(std::string_view i_key,
                     const options::OptionValue& i_value);
  // print, the load, and the warnings and errors of the plugin.
  const PluginLog& log() const;

  // The source of the id serves now: its connect function runs as a task of
  // the plugin, and the helper that it gives goes to the app. What served the
  // same before ends first. Nothing if the plugin is off or failed, or
  // registered no such source.
  void connectSource(HelperSource i_kind, std::string_view i_id);
  // The helper of the source ends, unless it serves another one too, and the
  // task of connect if it runs.
  void disconnectSource(HelperSource i_kind);
  // The helper that connect gave runs.
  bool servesSource(HelperSource i_kind) const;
  // The helper that serves adb says that it reaches its source.
  bool adbConnected() const;
  // connect runs, and has given no helper yet.
  bool connectsSource(HelperSource i_kind) const;

  // The tree of a rail page, from its first show on. None before, and for an
  // id that the plugin did not register.
  const Component* pageTree(std::string_view i_id) const;
  // The page shows: build(page) runs as a task of the plugin at the first
  // show, then onShow(page). Nothing if it shows already, or if the plugin is
  // off or failed.
  void showPage(std::string_view i_id);
  // The page no longer shows: onHide(page) runs as a task of the plugin.
  void hidePage(std::string_view i_id);
  bool isShown(std::string_view i_id) const;
  // The rail page that the plugin asked for with plugin.showRailPage since the
  // last call, once. The last one, if it asked more than once.
  std::optional<std::string> takeWantedPage();
  // The same for the logcat panel. Nothing if the plugin registered none.
  // build runs at the first open, and onOpen at each one.
  const Component* logcatPanelTree() const;
  void openLogcatPanel();
  void closeLogcatPanel();
  // What the user did to a component of a page: its handler runs as a task of
  // the plugin, with the value of the event. Nothing for a component with no
  // handler for it.
  void handle(const ComponentEvent& i_event);

  // The plugin registered a card for the mirrors' panels.
  bool hasCard() const;
  // The tree of the card of the mirror, while the mirror runs. None before
  // startCard, after stopCard, and for a plugin with no card.
  const Component* cardTree(MirrorSlot i_slot) const;
  // The mirror started: a new card, and build(card, scrcpyChannel) runs as a
  // task of that card. An error turns the plugin off.
  void startCard(MirrorSlot i_slot);
  // The mirror stopped: the tasks of its card end, the fingers and keys that
  // the plugin holds on it are forgotten, and the tree goes.
  void stopCard(MirrorSlot i_slot);

  // Runs a function action as a new task: at once, until it ends or waits. The
  // task belongs to the card of i_card, or to the plugin. An error turns the
  // plugin off. Nothing runs if it is off. Gives the id of the task if it has
  // not ended: it waits, or yielded at the end of its time.
  std::optional<uint64_t> call(const FunctionRef& i_function,
                               const CallArgs& i_args,
                               std::optional<MirrorSlot> i_card = std::nullopt);
  // The task of a call has not ended yet.
  bool runs(uint64_t i_task) const;
  // Ends the task of a call that waits, as t:cancel() does: its <close>
  // variables run. An error in one turns the plugin off.
  void cancel(uint64_t i_task);
  // Gives the answer of an exec to the task that waits for it. False if the
  // ticket is not one of this plugin. The task gets it at the next tick.
  bool finishExec(const ExecDone& i_done);
  // The same for the answer of a scan of the log, which it takes if it is one
  // of this plugin.
  bool finishScan(LogScanDone& o_done);

  // The log of a source of the plugin no longer shows: its onClosed starts.
  // False if the source is not one of this plugin.
  bool logSourceClosed(const LogSourceClosed& i_closed);
  // Starts the onSave of the source. False if the source is not one of this
  // plugin with such a function, or if too many tasks live.
  bool startLogSave(const LogSaveStart& i_start);

  // The plugin has a function of config.onChanged.
  bool listensConfig() const;
  // It listens, and has seen no configuration yet.
  bool needsConfigText() const;
  // The first text that the listener sees: it is kept, with no call.
  void seeConfig(std::string_view i_text);
  // The configuration is this now: config.onChanged runs as a task of the
  // plugin, if the text is new for it.
  void configChanged(std::string_view i_text);
  // The answer of a change of the configuration. False if another plugin asked
  // for it. The task that waits gets it at the next tick.
  bool finishApply(const ApplyDone& i_done);

  // The user is in this field of the log, and its text or its cursor is new:
  // onEdit starts, in place of the one before. For a field that the plugin does
  // not listen to, as leaveLogField.
  void editLogField(const LogFieldText& i_field);
  // The user is in no field of the log: the rows of the plugin go.
  void leaveLogField();
  // What the plugin suggests for the field.
  const LogFieldRows& logFieldRows() const;
  // The pause in typing must not apply the text.
  bool holdsLogField() const;
  // The user picked this row of the plugin: its onPicked starts.
  void pickLogField(size_t i_group, size_t i_row);
  // What onPicked made of the text, once.
  std::optional<LogFieldEdit> takeLogFieldEdit();

  // Once each frame: continues the tasks whose wait is over, until i_budgetEnd.
  void tick(TimePoint i_budgetEnd);
  // When a task needs the next tick: now if one is ready, the end of the
  // nearest sleep, or none.
  std::optional<TimePoint> nextWake() const;
  // Ends all tasks, as t:cancel() does, before the plugin goes. Then each
  // finger and key that the plugin holds down goes up, on each mirror.
  void stop();
  // An event of the mouse that goes to the mirror of i_slot: onInput of the
  // overlay of that mirror sees it, as a call that is not a task. An error
  // turns the plugin off.
  void watch(MirrorSlot i_slot, const PointerEvent& i_event);
  // The display of the mirror of i_slot changed: onResize(w, h) of its overlay
  // starts as a task.
  void resized(MirrorSlot i_slot, const ScreenInfo& i_display);
  // Runs the painter of rows of the plugin, and appends its paints. i_version
  // changes with i_context. Nothing for a plugin with no painter, or that is
  // off. An error turns the plugin off, and gives no paint.
  void paintLine(const LogContext& i_context, uint64_t i_version,
                 const LogLineView& i_line, LogPanel i_panel,
                 std::vector<LogPaint>& o_paints);
  // The same for the painter of the query, when there is an active search.
  void paintQuery(const LogContext& i_context, uint64_t i_version,
                  std::vector<LogPaint>& o_paints);
  // Rises when the paints of the plugin may have changed: an option changed,
  // the plugin asked, or it failed.
  uint64_t paintEpoch() const;

  // The draw function of a Custom area of the card of i_card, once for a
  // frame.
  void drawCustom(const Custom& i_custom, CustomCanvas& o_canvas,
                  MirrorSlot i_card);
  // The release_all function of a Custom area, if it has one.
  void releaseCustom(const Custom& i_custom, MirrorSlot i_card);

  // The bytes that the Lua state holds now.
  uint64_t memoryUsed() const;
  // The tasks that live now.
  size_t taskCount() const;

 private:
  struct Impl;
  explicit LuaPlugin(std::unique_ptr<Impl> i_impl);

  std::unique_ptr<Impl> m_impl;
};

}  // namespace iv::plugin
