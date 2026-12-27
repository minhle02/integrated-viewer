#pragma once

#include <array>
#include <chrono>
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

// A remote source of ADB that a plugin offers.
struct AdbSourceChoice {
  std::string value;  // "plugin/id", as setAdbSource takes it
  std::string title;
};

// What the app's ADB connections reach now.
enum AdbLink : uint8_t {
  ADB_LINK_LOCAL = 0,  // the server of this machine
  ADB_LINK_LOADING,    // a remote source that connects, or lost its server
  ADB_LINK_ON,         // a remote source whose helper reaches its server
  ADB_LINK_FAILED,     // a remote source with no helper
  ADB_LINK_MAX,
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
  // folder is unpacked into i_packCache, then loaded as a folder; with no
  // cache, a pack does not load.
  explicit PluginHost(std::vector<std::filesystem::path> i_folders,
                      const Limits& i_limits = {},
                      std::unique_ptr<AssetSource> i_assets = nullptr,
                      kvstorage::Store* o_store = nullptr,
                      std::filesystem::path i_packCache = {});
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
  // The helpers of the window. It must outlive this object, or be set to none
  // before it goes. None: a spawn gives "failed".
  void setProcessHelpers(ProcessHelpers* o_helpers);
  void setWorkerHelpers(WorkerHelpers* o_helpers);
  // Whether the window runs programs as helpers, as a remote source needs.
  bool runsProcesses() const { return m_helpers.processes != nullptr; }

  // The sources that the plugins that run registered, in their order.
  std::vector<AdbSourceChoice> adbSources() const;
  // The source that the user picked: ConnectionSettings::LOCAL, or "plugin/id",
  // which may be of a plugin that is not there.
  const std::string& adbSource() const;
  // The user picked a source. It is kept. Each ADB connection ends, the helper
  // of the source before ends, and connect of a remote one runs at the next
  // tick. Nothing if it is picked already.
  void setAdbSource(std::string_view i_source);
  AdbLink adbLink() const;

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
  // Changes when the paints may have: the plugins loaded again, one was turned
  // off or on or failed, an option changed, or a plugin asked.
  uint64_t paintRevision() const;

  // Counts the loads. A user of the plugins knows by it that they are new.
  uint64_t generation() const;

 private:
  void loadAll();
  bool isRemote() const;
  // Runs connect of the picked source, once its plugin and the helpers of the
  // window are there.
  void startAdbSource();
  // The plugin of the picked source, if it can connect. Null: missing, off or
  // broken.
  LuaPlugin* sourcePlugin() const;
  // The plugin of a folder: loaded, off, or broken, at its index.
  std::unique_ptr<LuaPlugin> loadOne(const std::filesystem::path& i_folder,
                                     uint32_t i_index);
  // Starts or stops the cards of each mirror whose state changed.
  void followMirrors();
  // Gives each overlay a slot for each plugin.
  void resizeScenes();
  TimePoint now() const;

  std::vector<std::filesystem::path> m_folders;
  std::filesystem::path m_packCache;
  Limits m_limits;
  // Before the plugins, so that they outlive them.
  std::unique_ptr<AssetSource> m_assets;
  kvstorage::Store* m_store;
  std::unique_ptr<OptionStore> m_options;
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
  std::string m_adbSource;
  // connect of the source ran since its plugin loaded.
  bool m_adbStarted = false;
  // The plugin that goes first in the next tick.
  size_t m_turn = 0U;
};

}  // namespace iv::plugin
