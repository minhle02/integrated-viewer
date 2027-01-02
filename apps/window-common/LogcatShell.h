#pragma once

#include <optional>
#include <span>
#include <string>

#include "ConfigWindow.h"
#include "FeatureLink.h"
#include "SettingsPageEffects.h"
#include "WindowConfigAccess.h"
#include "WindowPlugins.h"
#include "iv/integrated/app/IntegratedUpdate.h"
#include "iv/integrated/ui/Rail.h"
#include "iv/integrated/ui/ShellView.h"
#include "iv/logcat/app/AppUpdate.h"
#include "iv/logcat/ui/AppView.h"
#include "iv/menubar/app/MenuBarUpdate.h"
#include "iv/menubar/ui/MenuBarView.h"
#include "iv/mvu/EffectRunner.h"
#include "iv/mvu/Runtime.h"
#include "iv/settingspage/app/SettingsPageUpdate.h"
#include "iv/settingspage/ui/SettingsPageView.h"
#include "iv/ui/Fonts.h"
#include "iv/ui/Look.h"
#include "iv/ui/Window.h"

namespace iv::apps {

// What the window of a logcat app is made of. All the references must outlive
// the shell.
struct LogcatShellParts {
  ui::Window& window;
  WindowPlugins& plugins;
  mvu::Runtime<menubar::MenuBarUpdate>& bar;
  mvu::Runtime<logcat::AppUpdate>& logcat;
  // What a change of device goes to. Empty: the app has no devices.
  std::span<FeatureLink* const> links;
  // At the left end of the menu bar. Empty: none.
  std::string title;
  // Whether the app has a way to the devices.
  bool devices = false;
  // What the export and import windows use: the files of the platform, and the
  // settings, or none.
  config::ConfigHost& configHost;
  kvstorage::Store* settings = nullptr;
};

// What the last frame asks of the app.
struct LogcatShellFrame {
  logcat::AppViewResult logcat;
  // The index of the button of the rail that was pressed.
  std::optional<size_t> pressed;
};

// The window of a logcat app: the integrated app's window with two pages of
// its own, Logcat and Settings, and the pages of the plugins. The rail is at
// the left, and the menu bar over the page shown.
class LogcatShell {
 public:
  // What a change of device asks while the stream starts or runs.
  static constexpr const char* CHANGE_QUESTION =
      "Changing device will stop the logcat. Are you sure?";

  // i_page is the page at the start. The Integrated page, which this window
  // has not, becomes the Logcat page. i_plugin is the page of PAGE_PLUGIN.
  LogcatShell(LogcatShellParts i_parts, const ui::FontSet i_fonts,
              integrated::Page i_page = integrated::PAGE_LOGCAT,
              integrated::PluginPageRef i_plugin = {});
  LogcatShell(const LogcatShell&) = delete;
  LogcatShell& operator=(const LogcatShell&) = delete;

  // Steps the runtimes and the plugins, and draws the window. i_buttons are
  // the buttons that a site added to the rail.
  LogcatShellFrame draw(std::span<const integrated::RailButton> i_buttons = {});

  // Shows the Logcat page.
  void showLog();

  // What the Logcat page keeps between frames: what it offers, and its panels.
  logcat::AppViewMemory& memory() { return m_memory; }

  // The theme and the fonts of the last frame.
  const ui::Look& look() const { return m_look; }

 private:
  // The shell's commands are of the layouts, which this window has not.
  class NoEffects final : public mvu::EffectRunner<integrated::IntegratedCmd,
                                                   integrated::IntegratedMsg> {
   public:
    void run(const integrated::IntegratedCmd& /*i_cmd*/,
             const mvu::Dispatch<integrated::IntegratedMsg>& /*i_dispatch*/)
        override {}
  };

  LogcatShellParts m_parts;
  ui::Look m_look;
  logcat::AppViewMemory m_memory;
  logcat::AppViewResult m_after;  // of the last frame drawn
  ConfigWindow m_config;
  // What the plugins read and change of the configuration.
  WindowConfigAccess m_configAccess;
  NoEffects m_noEffects;
  mvu::Runtime<integrated::IntegratedUpdate> m_shell;
  SettingsPageEffects m_settingsEffects;
  mvu::Runtime<settingspage::SettingsPageUpdate> m_settingsPage;
  settingspage::SettingsPageMemory m_settingsMemory;
  integrated::Pages m_pages;
};

}  // namespace iv::apps
