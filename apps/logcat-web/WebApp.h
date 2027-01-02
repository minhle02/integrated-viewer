#pragma once

#include <array>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "BrowserWorkerHelpers.h"
#include "BundledFonts.h"
#include "LogcatLink.h"
#include "LogcatShell.h"
#include "MenuBarEffects.h"
#include "PluginTempFiles.h"
#include "WebConfigHost.h"
#include "WebDrop.h"
#include "WebHost.h"
#include "WebVolumes.h"
#include "WindowLogAccess.h"
#include "WindowLogSources.h"
#include "WindowPlugins.h"
#include "WindowSystemAccess.h"
#include "Wiring.h"
#include "iv/adbdevicejobs/AdbDeviceJobsHub.h"
#include "iv/base/Error.h"
#include "iv/bridge/EngineSwitch.h"
#include "iv/kvstorage/Store.h"
#include "iv/logcat/app/AppUpdate.h"
#include "iv/logcat/app/EngineSource.h"
#include "iv/logcat/app/ForkTicket.h"
#include "iv/logcat/app/LogcatEffects.h"
#include "iv/logcat/app/ScanGate.h"
#include "iv/logcat/app/StreamSource.h"
#include "iv/logcat/app/volumes/Volumes.h"
#include "iv/logcat/ui/AppView.h"
#include "iv/menubar/app/MenuBarSource.h"
#include "iv/menubar/app/MenuBarUpdate.h"
#include "iv/mvu/Runtime.h"
#include "iv/platform/BrowserDownload.h"
#include "iv/platform/BrowserNav.h"
#include "iv/platform/OpfsCacheStore.h"
#include "iv/platform/OpfsFolderStore.h"
#include "iv/platform/OpfsTempFileStore.h"
#include "iv/platform/ProgramLoop.h"
#include "iv/platform/ThreadPool.h"
#include "iv/ports/KvBackend.h"
#include "iv/ui/Fonts.h"
#include "iv/ui/Window.h"

namespace iv::web {

// The whole web app. main() returns while the page lives on, so it is kept on
// the heap and never destroyed: closing the page ends everything.
class WebApp {
 public:
  // Starts the engine's thread.
  static std::expected<std::unique_ptr<WebApp>, base::Error> create();

  WebApp(const WebApp&) = delete;
  WebApp& operator=(const WebApp&) = delete;

  // What happens at each animation frame of the browser.
  void tick();

  // Writes the settings that wait. The page calls it when it is hidden or
  // closed, as it cannot be sure of another frame.
  void flushSettings();

 private:
  using Runtime = mvu::Runtime<logcat::AppUpdate>;

  WebApp(apps::FontFiles i_fontFiles, std::unique_ptr<ui::Window> i_window,
         const ui::FontSet i_fonts, std::optional<std::string> i_title);

  // Where a download is made.
  WebVolumes::Downloads downloads();

  // Where the app's messages come from: the engine, and the streamer if the
  // page has one.
  std::vector<std::reference_wrapper<mvu::Source<logcat::AppMsg>>> sources();

  // The menu bar's source of the devices, if the page has devices.
  std::vector<std::reference_wrapper<mvu::Source<menubar::MenuBarMsg>>>
  barSources();

  // The menu bar at the start: the theme picked before. No theme: the theme
  // of the system.
  menubar::MenuBarState barStart() const;

  // The ticket of the tab that opened this one, if one did and the page has
  // devices.
  std::optional<logcat::ForkTicket> forkTicket() const;

  // In the order they depend on each other.
  apps::FontFiles m_fontFiles;  // the window reads from them
  std::unique_ptr<ui::Window> m_window;
  ui::FontSet m_fonts;
  std::string m_title;  // at the left end of the menu bar; empty: none
  // The loop of the device features and of the plugins' work on the devices.
  // It runs once they are made (see m_running), and stops before they end.
  std::unique_ptr<platform::ProgramLoop> m_loop;
  adbdevicejobs::AdbDeviceJobsHub m_deviceJobs;
  // What the engine of the page uses. The caches are cleared at the start, as
  // an earlier visit may have left some.
  std::unique_ptr<platform::OpfsCacheStore> m_caches;
  std::unique_ptr<platform::ThreadPool> m_pool;
  // Where the files to download are made, and the files that the helpers of
  // the plugins write, on the same thread.
  std::unique_ptr<platform::OpfsTempFileStore> m_saves;
  platform::BrowserDownload m_download;
  platform::OpfsFolderStore m_pluginFiles;
  // After what it uses, and before what holds a reference to it.
  Wiring m_wiring;
  // After the last feature of the loop, so that the loop stops first.
  platform::ProgramLoop::Running m_running;
  // Taken out of the address at once, so that a reload is a plain page.
  std::optional<logcat::ForkTicket> m_ticket;
  WebHost m_host;
  // The settings of the user, read before the first frame.
  std::unique_ptr<ports::KvBackend> m_settingsBackend;
  kvstorage::Store m_settings;
  logcat::Volumes m_volumes;  // filled before anything is asked of them
  // The engine that the app sees: that of the page, or of a source of a plugin.
  bridge::EngineSwitch m_engines;
  // The scans of the plugins go through it, beside the app.
  logcat::ScanGate m_gate;
  logcat::LogcatEffects m_effects;
  logcat::EngineSource m_source;
  std::optional<logcat::StreamSource> m_streamSource;
  Runtime m_runtime;
  // The menu bar, and its link to the log, which a page with no devices
  // does not give it.
  apps::LogcatLink m_logcatLink;
  std::array<apps::FeatureLink*, 1U> m_links;
  std::span<apps::FeatureLink* const> m_linked;
  apps::MenuBarEffects m_barEffects;
  std::optional<menubar::MenuBarSource> m_barSource;
  mvu::Runtime<menubar::MenuBarUpdate> m_bar;
  // The helpers of the plugins, as Workers of the page: before the plugins.
  BrowserWorkerHelpers m_workers;
  apps::WindowPlugins m_plugins;
  apps::PluginTempFiles m_tempFiles;
  apps::WindowLogAccess m_logAccess;
  apps::WebConfigHost m_configHost;
  apps::LogcatShell m_shell;
  // Files and folders dropped on the log.
  WebDrop m_drop;
  // The logs that the plugins add.
  apps::WindowLogSources m_logSources;
  apps::WindowSystemAccess m_systemAccess;
  // The buttons that the site added to the rail with window.ivNav.
  platform::BrowserNav m_nav;
  std::function<void()> m_wake;
  logcat::AppViewResult m_after;  // of the last frame drawn
};

}  // namespace iv::web
