#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "iv/kvstorage/Store.h"
#include "iv/plugin/core/OptionStore.h"
#include "iv/plugin/host/PluginListSettings.h"
#include "iv/plugin/lua/LuaPlugin.h"

namespace iv::plugin {

// A source of ADB or of the mirrors that a plugin offers.
struct HelperSourceChoice {
  std::string
      value;  // "plugin/id", as setAdbSource and setMirrorSource take it
  std::string title;
  // Of a mirror source: the ADB source that goes with it, as setAdbSource takes
  // it. Empty: none.
  std::string adbSource;
};

// What the app's ADB connections reach now.
enum AdbLink : uint8_t {
  ADB_LINK_LOCAL = 0,  // the server of this machine
  ADB_LINK_LOADING,    // a remote source that connects, or lost its server
  ADB_LINK_ON,         // a remote source whose helper reaches its server
  ADB_LINK_FAILED,     // a remote source with no helper
  ADB_LINK_MAX,
};

// The folders of the host beside those of the plugins.
struct HostFolders {
  // Where the packs are unpacked. Empty: a pack does not load.
  std::filesystem::path packs{};
  // What the page gave to each plugin: see PluginArguments. Empty: no plugin
  // has arguments.
  std::filesystem::path arguments{};
};

// The plugins of a window. It finds them in folders and loads them: each
// subfolder that has a plugin.toml is a plugin. A plugin that does not load is
// still in the list, with its error, and the others load. It gives them the
// channels of the window, starts and stops the card of each mirror, and runs
// their tasks. Used on the UI thread only.
class PluginHost {
 public:
  // The built-in folders come first. A plugin of a later folder replaces one of
  // an earlier folder that has the same name, in its place. A folder that does
  // not exist has no plugins. The declared files of the plugins come from
  // i_assets; with none, from their folders. The store keeps the values of the
  // options and the plugins that are off, and must outlive this object. With
  // none, both are kept in memory, for this run only. A pack (.ivplugin) in a
  // folder is unpacked, then loaded as a folder.
  explicit PluginHost(std::vector<std::filesystem::path> i_folders,
                      const Limits& i_limits = {},
                      std::unique_ptr<AssetSource> i_assets = nullptr,
                      kvstorage::Store* o_store = nullptr,
                      HostFolders i_own = {});
  PluginHost(const PluginHost&) = delete;
  PluginHost& operator=(const PluginHost&) = delete;

  // The time that the tasks of all plugins share in each frame.
  static constexpr std::chrono::milliseconds FRAME_BUDGET{4};

  // The channels of the window. Each must outlive this object, or be set to
  // none before it goes. None: the calls get "no device", or are dropped.
  void setAdbDeviceChannel(AdbDeviceChannel* o_channel);
  void setScrcpyChannel(MirrorSlot i_slot, ScrcpyChannel* o_channel);
  AdbDeviceChannel* adbDeviceChannel() const;
  ScrcpyChannel* scrcpyChannel(MirrorSlot i_slot) const;
  // The log of the window, as the channels. None: its scans get "no log".
  void setLogAccess(LogAccess* o_log);
  // The configuration of the app and the file chooser, as the channels. None:
  // their calls get a reason.
  void setConfigAccess(ConfigAccess* o_config);
  void setFilePicker(FilePicker* o_files);
  // The temporary files of the plugins, the same way.
  void setTempFiles(TempFiles* o_files);
  // The sources of logs that the plugins add. None: addSource gets a reason.
  void setLogSources(LogSources* o_sources);
  // The log of a source no longer shows: the plugin that added it hears of it.
  // Not to be called from a call of a plugin.
  void logSourceClosed(const LogSourceClosed& i_closed);
  // The plugin that added the source saves its log: its onSave starts, and
  // tells how it goes with LogSources::report. False if it cannot start. Not to
  // be called from a call of a plugin.
  bool startLogSave(const LogSaveStart& i_start);
  // The browser and the save dialog of the system. None: the calls get a
  // reason.
  void setSystemAccess(SystemAccess* o_system);

  // Whether a plugin has a function of config.onChanged, and whether one has
  // seen no configuration yet.
  bool listensConfig() const;
  bool needsConfigText() const;
  // The first text for those that have seen none, with no call.
  void seeConfig(std::string_view i_text);
  // The configuration is this now: each plugin for which the text is new hears
  // of it.
  void configChanged(std::string_view i_text);
  // The answer of a change of the configuration. The task that waits for it
  // gets it at the next tick.
  void finishApply(const ApplyDone& i_done);

  // The helpers of the window. It must outlive this object, or be set to none
  // before it goes. None: a spawn gives "failed".
  void setProcessHelpers(ProcessHelpers* o_helpers);
  void setWorkerHelpers(WorkerHelpers* o_helpers);
  // Whether the window runs programs as helpers, as a remote source needs.
  bool runsProcesses() const { return m_helpers.processes != nullptr; }

  // The sources that the plugins that run registered, in their order.
  std::vector<HelperSourceChoice> sources(HelperSource i_kind) const;
  // The source that the user picked: ConnectionSettings::LOCAL, or "plugin/id",
  // which may be of a plugin that is not there.
  const std::string& adbSource() const {
    return m_sources.at(HELPER_SOURCE_ADB).value;
  }
  // The user picked a source. It is kept. Each ADB connection ends, the helper
  // of the source before ends, and connect of a remote one runs at the next
  // tick. Nothing if it is picked already.
  void setAdbSource(std::string_view i_source);
  AdbLink adbLink() const;

  // Where the mirrors of the window come from: "plugin/id", or empty for no
  // helper. The caller keeps the choice. The helper of the source before ends,
  // unless it serves ADB too, and connect of the new one runs at the next tick.
  void setMirrorSource(std::string_view i_source);
  // The user picked the mirror source that is set: the ADB source that goes
  // with it is set too, if it has one. Not for a source that was saved, so that
  // the user can pick another ADB source after it.
  void setAdbSourceOfMirror();
  // Why a mirror cannot come from the source that is set, for people. Nothing
  // while its helper runs, and while connect may still give one.
  std::optional<std::string> mirrorFault() const;

  // Reads all the folders, and the plugins that are off, again. The tasks of
  // the old plugins end first, and what they hold down goes up. Then the old
  // plugins are gone: nothing may hold them. generation() changes. The cards
  // start again at the next tick. A plugin that is off is listed, but not
  // loaded.
  void reload();

  // Turns one plugin off or on, and keeps that. The plugin stops, and is
  // listed again in its place: off, or loaded from its folder, with its cards
  // on the mirrors that run. The other plugins go on. generation() changes.
  // Nothing if no plugin has the name, or if it already is so.
  void setOff(std::string_view i_name, bool i_off);

  // Once each frame: starts the cards of a mirror that started, and stops
  // those of a mirror that stopped. Gives the answers of exec to the plugins.
  // Then runs their tasks within FRAME_BUDGET, in turns that start at another
  // plugin in each frame.
  void tick();

  // How long until a task needs a frame: zero if one is ready, the time to the
  // nearest sleep, or none.
  std::optional<std::chrono::milliseconds> nextWake() const;

  // An event of the mouse on the picture of the mirror of i_slot, in display
  // pixels. True: the capture of its overlay took it, and the device must not
  // get it. False: it goes to the device, and the plugins that watch that
  // overlay see it. A drag of a selection shorter than i_shortest display
  // pixels is a click.
  bool pointer(MirrorSlot i_slot, const PointerEvent& i_event,
               float i_shortest);

  // The overlay of all plugins over the mirror of i_slot. When the mirror
  // stops, its shapes go and its capture ends.
  OverlayScene& scene(MirrorSlot i_slot);
  const OverlayScene& scene(MirrorSlot i_slot) const;

  std::span<const std::unique_ptr<LuaPlugin>> plugins() const;

  // What is applied to the log now, which the painters read.
  void setLogContext(LogContext i_context);
  // Whether a plugin that runs has a painter of rows, or of the query.
  bool paintsLines() const;
  bool paintsQuery() const;
  // Appends the paints of each plugin, in the order of the list: a later one
  // is over an earlier one.
  void paintLine(const LogLineView& i_line, LogPanel i_panel,
                 std::vector<LogPaint>& o_paints);
  void paintQuery(std::vector<LogPaint>& o_paints);
  // The answer of a scan of the log: the task that waits for it gets it at the
  // next tick. One that no plugin waits for is dropped.
  void finishScan(LogScanDone i_done);

  // The field of the log that the user is in, or none, in each frame. When it
  // is new, the field listeners of the plugins hear of it.
  void seeLogField(const std::optional<LogFieldText>& i_field);
  // What the plugins suggest for that field, in the order of the list, up to
  // LogFieldRows::MOST rows. Their notes are one line. Valid until the next
  // call of this function.
  const LogFieldRows& logFieldRows();
  // Whether a plugin holds the text of that field.
  bool holdsLogField() const;
  // The user picked a row, counted through the groups that logFieldRows gave
  // last.
  void pickLogField(size_t i_row);
  // What a pick made of the text of that field, once.
  std::optional<LogFieldEdit> takeLogFieldEdit();

  // Changes when the paints may have: the plugins loaded again, one was turned
  // off or on or failed, an option changed, or a plugin asked.
  uint64_t paintRevision() const;

  // Counts the loads. A user of the plugins knows by it that they are new.
  uint64_t generation() const;

 private:
  void loadAll();
  bool isRemote() const;
  // Runs connect of each source that is set, once its plugin and the helpers of
  // the window are there.
  void startSources();
  // The source is another one: what served it ends.
  void changeSource(HelperSource i_kind, std::string_view i_source);
  // Whether the source has no helper, and none comes.
  bool isSourceLost(HelperSource i_kind) const;
  // The plugin of the source that is set, if it can connect. Null: missing, off
  // or broken.
  LuaPlugin* sourcePlugin(HelperSource i_kind) const;
  // The plugin of a folder: loaded, off, or broken, at its index.
  std::unique_ptr<LuaPlugin> loadOne(const std::filesystem::path& i_folder,
                                     uint32_t i_index);
  // Starts or stops the cards of each mirror whose state changed.
  void followMirrors();
  // Gives each overlay a slot for each plugin.
  void resizeScenes();
  TimePoint now() const;

  std::vector<std::filesystem::path> m_folders;
  HostFolders m_own;
  Limits m_limits;
  // Before the plugins, so that they outlive them.
  std::unique_ptr<AssetSource> m_assets;
  kvstorage::Store* m_store;
  std::unique_ptr<OptionStore> m_options;
  // What the plugins keep for themselves.
  std::unique_ptr<OptionStore> m_storage;
  // The names of the plugins that the user turned off.
  PluginListSettings::Names m_off;
  PluginChannels m_channels;
  PluginHelpers m_helpers;
  std::array<OverlayScene, MIRROR_SLOT_MAX> m_scenes;
  std::vector<std::unique_ptr<LuaPlugin>> m_plugins;
  // The mirrors whose cards run.
  std::array<bool, MIRROR_SLOT_MAX> m_cardsRun{};
  // The last display size of each mirror that was not 0.
  std::array<ScreenInfo, MIRROR_SLOT_MAX> m_displays{};
  uint64_t m_generation = 0U;
  LogContext m_logContext;
  // Counts the contexts. 0: none was set.
  uint64_t m_logVersion = 0U;
  // The field of the log that the plugins heard of last, and the generation of
  // the plugins then.
  std::optional<LogFieldText> m_logField;
  uint64_t m_logFieldSeen = 0U;
  LogFieldRows m_logFieldRows;
  // Whose row each of m_logFieldRows is.
  struct RowOwner {
    size_t plugin = 0U;
    size_t group = 0U;
    size_t row = 0U;
  };
  std::vector<RowOwner> m_logFieldOwners;
  // A source that is set.
  struct Source {
    std::string value;     // "plugin/id", or one with no helper
    bool started = false;  // connect ran since its plugin loaded
  };
  std::array<Source, HELPER_SOURCE_MAX> m_sources;
  // The plugin that goes first in the next tick.
  size_t m_turn = 0U;
};

}  // namespace iv::plugin
