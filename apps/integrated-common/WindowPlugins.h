#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "WindowAdbDeviceChannel.h"
#include "iv/adbdevicejobs/AdbDeviceJobsHub.h"
#include "iv/kvstorage/Store.h"
#include "iv/options/OptionCatalog.h"
#include "iv/plugin/host/PluginHost.h"
#include "iv/settingspage/ui/SettingsPageView.h"

namespace iv::apps {

// The plugins of a window: the host, the adbDeviceChannel that it gives them,
// and the parts of the settings page: the parts of the app, then a part for
// each plugin with options. Each mirror sets its scrcpyChannel on the host.
// The window ticks this object once in each frame, before it draws. On the UI
// thread.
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

  // Runs the plugins for this frame, and asks for the next frame that a task
  // needs. After a load of the plugins, the catalog is built again.
  void tick();

  // The parts of the app, such as Appearance, before those of the plugins.
  void setAppParts(std::vector<options::OptionPart> i_parts);
  size_t appPartCount() const { return m_appParts.size(); }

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

 private:
  void buildCatalog();

  std::function<void(uint32_t)> m_redrawWithin;
  // Before the host: a plugin may call it while it ends.
  WindowAdbDeviceChannel m_adb;
  plugin::PluginHost m_host;
  std::vector<options::OptionPart> m_appParts;
  options::OptionCatalog m_catalog;
  // The generation of the host that the catalog was built for.
  uint64_t m_built = 0U;
};

}  // namespace iv::apps
