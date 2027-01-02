#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "WindowAdbDeviceChannel.h"
#include "WindowFieldSuggester.h"
#include "WindowLogPainter.h"
#include "WindowLogcatPanels.h"
#include "iv/adbdevicejobs/AdbDeviceJobsHub.h"
#include "iv/integrated/app/IntegratedState.h"
#include "iv/integrated/ui/Rail.h"
#include "iv/kvstorage/Store.h"
#include "iv/options/OptionCatalog.h"
#include "iv/plugin/host/PluginHost.h"
#include "iv/plugin/ui/ComponentPainter.h"
#include "iv/settingspage/ui/SettingsPageView.h"
#include "iv/ui/Look.h"

namespace iv::apps {

// The plugins of a window: the host, the adbDeviceChannel that it gives them,
// the pages of the plugins on the rail, and the parts of the settings page: the
// parts of the app and Connection, then a part for each plugin with options.
// Each mirror sets its scrcpyChannel on the host. The window ticks this object
// once in each frame, before it draws. On the UI thread.
class WindowPlugins {
 public:
  // What the window gives to its plugins.
  struct Window {
    // The serial of the device that the device bar chose now. None: no device.
    std::function<std::optional<std::string>()> serial;
    // Asks for a frame, on any thread.
    std::function<void()> wake;
    // Asks for a frame within so many milliseconds.
    std::function<void(uint32_t)> redrawWithin;
    // Where the packs of the plugins are unpacked. None: a pack does not load.
    std::filesystem::path packCache;
    // What the page gave to the plugins: see plugin::PluginArguments. None:
    // they have no arguments.
    std::filesystem::path arguments{};
  };

  // The folders are in the order of PluginHost. The store keeps the options
  // and the plugins that are off; none: they live only in this run. i_assets
  // gives the declared files of the plugins; none: their folders. The hub and
  // the store must outlive this object.
  WindowPlugins(std::vector<std::filesystem::path> i_folders,
                adbdevicejobs::AdbDeviceJobsHub& o_jobs, Window i_window,
                kvstorage::Store* o_store,
                std::unique_ptr<plugin::AssetSource> i_assets = nullptr);
  WindowPlugins(const WindowPlugins&) = delete;
  WindowPlugins& operator=(const WindowPlugins&) = delete;

  plugin::PluginHost& host() { return m_host; }

  // The painters of the plugins, for the log views.
  logcat::LogPainter& logPainter() { return m_logPainter; }

  // What the plugins suggest for the fields of the log views.
  logcat::FieldSuggester& fieldSuggester() { return m_fieldSuggester; }

  // The panels of the plugins, for the side panel of the Logcat page.
  logcat::SideTabExtra& logcatPanels() { return m_logcatPanels; }

  // Runs the plugins for this frame, and asks for the next frame that a task
  // needs. After a load of the plugins, the catalog is built again.
  void tick();

  // The parts of the app, such as Appearance, before those of the plugins.
  void setAppParts(std::vector<options::OptionPart> i_parts);
  // More entries of the part Connection, after the ADB source. They are asked
  // for at each build of the catalog. Call it before setAppParts.
  void setConnectionEntries(
      std::function<std::vector<options::OptionEntry>()> i_entries) {
    m_connectionEntries = std::move(i_entries);
  }
  size_t appPartCount() const { return m_shownAppParts; }

  // The parts of the settings page. An entry of a plugin finds the plugin by
  // its name at each call, so it holds no plugin: one that is gone reads its
  // default, and keeps nothing. A write of the page runs options.onChanged; a
  // reset does too, with the default.
  const options::OptionCatalog& catalog() const { return m_catalog; }

  // A row for each plugin, in the order of the host.
  std::vector<settingspage::PluginRow> pluginRows() const;

  // Turns a plugin off or on, and keeps that. See PluginHost::setOff.
  void setOff(std::string_view i_name, bool i_off);
  // Loads all the plugins again.
  void reload();

  // An item of the rail for each page of the plugins that run, in the order
  // of the host, then of their calls.
  std::vector<integrated::RailPage> railPages() const;
  std::vector<integrated::PluginPageRef> pageRefs() const;
  // Whether the pages may have changed since the last call: the plugins
  // loaded again, or one was turned off or on.
  bool takePagesChanged();
  // The page that a plugin asked for in this frame, once: the window shows it,
  // as if the user picked it on the rail.
  std::optional<integrated::PluginPageRef> takeWantedPage();
  // The page of a plugin that shows in this frame, or none. Called once in
  // each frame, before the draw: a page that shows runs its build at the first
  // show and its onShow, and the page that it replaces runs its onHide.
  void showPage(const std::optional<integrated::PluginPageRef>& i_page);
  // Draws the page in the current Dear ImGui area: its title, and its tree,
  // which scrolls. The handlers of what the user did run after the paint.
  void drawPage(const integrated::PluginPageRef& i_page,
                const ui::Look& i_look);

 private:
  void buildCatalog();
  // Asks for the frame that a task of the plugins needs, if one does.
  void wakeForTasks();
  plugin::LuaPlugin* pluginNamed(std::string_view i_name) const;

  std::function<void(uint32_t)> m_redrawWithin;
  // Before the host: a plugin may call it while it ends.
  WindowAdbDeviceChannel m_adb;
  plugin::PluginHost m_host;
  WindowLogPainter m_logPainter;
  WindowFieldSuggester m_fieldSuggester;
  WindowLogcatPanels m_logcatPanels;
  std::vector<options::OptionPart> m_appParts;
  std::function<std::vector<options::OptionEntry>()> m_connectionEntries;
  // m_appParts, and the part Connection if there is one.
  size_t m_shownAppParts = 0U;
  options::OptionCatalog m_catalog;
  // The generation of the host that the catalog was built for.
  uint64_t m_built = 0U;
  bool m_pagesChanged = true;
  // The page of a plugin that shows, as showPage last had it.
  std::optional<integrated::PluginPageRef> m_shown;
  // What the painter keeps for each page, by plugin and id. It goes when the
  // plugins load again.
  std::map<std::pair<std::string, std::string>, plugin::ComponentPainterMemory>
      m_painted;
};

}  // namespace iv::apps
