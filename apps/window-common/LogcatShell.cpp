#include "LogcatShell.h"

#include <array>
#include <chrono>
#include <utility>
#include <vector>

#include "AppearancePart.h"
#include "ConfigSettingsParts.h"
#include "FilterSetsPart.h"
#include "HandOver.h"
#include "LogcatPart.h"
#include "RemoteChips.h"
#include "iv/menubar/ui/ChangeDeviceDialog.h"
#include "iv/ui/Theme.h"

namespace iv::apps {
namespace {

integrated::IntegratedState start(const integrated::Page i_page,
                                  integrated::PluginPageRef i_plugin) {
  integrated::IntegratedState state;
  state.home = integrated::PAGE_LOGCAT;
  state.page = i_page < state.home ? state.home : i_page;
  state.pluginPage = std::move(i_plugin);
  return state;
}

// A logcat app has no terminal, and no layouts.
config::ConfigCatalog catalogOf(const LogcatShellParts& i_parts) {
  return {.lists = {FilterSetsPart::make(
              [logcat = &i_parts.logcat]() -> const logcat::AppState& {
                return logcat->state();
              },
              [logcat = &i_parts.logcat](logcat::AppMsg i_msg) {
                logcat->dispatch(std::move(i_msg));
              })},
          .settings = ConfigSettingsParts::all(&i_parts.plugins)};
}

}  // namespace

LogcatShell::LogcatShell(LogcatShellParts i_parts, const ui::FontSet i_fonts,
                         const integrated::Page i_page,
                         integrated::PluginPageRef i_plugin)
    : m_parts(std::move(i_parts)),
      m_config(catalogOf(m_parts), m_parts.configHost, m_parts.settings,
               m_parts.window.waker()),
      m_configAccess(
          m_config.catalog(), m_parts.configHost, m_parts.settings,
          m_parts.plugins.host(),
          {.settingsKept = [this] { m_config.settingsKept(); },
           .redrawWithin =
               [window = &m_parts.window](const uint32_t i_milliseconds) {
                 window->redrawWithin(i_milliseconds);
               }}),
      m_shell(start(i_page, std::move(i_plugin)), m_noEffects, {},
              m_parts.window.waker()),
      m_settingsEffects(m_parts.plugins),
      m_settingsPage({}, m_settingsEffects, {}, m_parts.window.waker()) {
  m_look.fonts = i_fonts;
  m_memory.offers = {.devices = m_parts.devices,
                     .newWindow = m_parts.devices,
                     .transfers = true};
  m_memory.painter = &m_parts.plugins.logPainter();
  m_memory.suggester = &m_parts.plugins.fieldSuggester();
  m_memory.sideTabExtra = &m_parts.plugins.logcatPanels();
  // The Appearance part of the settings page is the theme of the menu bar. The
  // Logcat part has no widget here.
  m_parts.plugins.setAppParts(
      {AppearancePart::make([this] { return m_parts.bar.state().theme; },
                            [this](std::optional<std::string> i_name) {
                              m_parts.bar.dispatch(
                                  menubar::ThemePicked{std::move(i_name)});
                            }),
       LogcatPart::make(
           std::array{logcat::LOG_VIEW_KIND_PAGE},
           [this]() -> const logcat::AppState& {
             return m_parts.logcat.state();
           },
           [this](logcat::AppMsg i_msg) {
             m_parts.logcat.dispatch(std::move(i_msg));
           })});
  m_pages.bar = [this](const integrated::Page i_shown) {
    // As in the integrated app, View is there, and off.
    const menubar::ViewPanel view{
        .offReason = i_shown == integrated::PAGE_SETTINGS
                         ? "The Settings page has no view settings"
                     : i_shown == integrated::PAGE_PLUGIN
                         ? "The page of a plugin has no view settings"
                         : "The Logcat page has no view settings"};
    menubar::MenuBarView::draw(
        {.state = m_parts.bar.state(),
         .devices = m_parts.devices,
         .title = m_parts.title,
         .view = &view,
         .remote = RemoteChips::of(m_parts.plugins.host())},
        m_look, m_parts.bar.dispatcher());
  };
  m_pages.logcat = [this] {
    m_after = logcat::AppView::fill(m_parts.logcat.state(), m_look, m_memory,
                                    m_parts.logcat.dispatcher());
  };
  m_pages.settings = [this] {
    const std::vector<settingspage::PluginRow> rows =
        m_parts.plugins.pluginRows();
    if (const auto request = settingspage::SettingsPageView::draw(
            {.state = m_settingsPage.state(),
             .parts = m_parts.plugins.catalog().parts(),
             .appParts = m_parts.plugins.appPartCount(),
             .plugins = rows,
             .configuration = true},
            m_look, m_settingsMemory, m_settingsPage.dispatcher())) {
      m_config.asked(*request);
    }
  };
  m_pages.banner = [this] { m_config.banner(m_look); };
  m_pages.plugin = [this](const integrated::PluginPageRef& i_shown) {
    m_parts.plugins.drawPage(i_shown, m_look);
  };
}

void LogcatShell::showLog() {
  m_shell.dispatch(integrated::PagePicked{integrated::PAGE_LOGCAT});
}

LogcatShellFrame LogcatShell::draw(
    const std::span<const integrated::RailButton> i_buttons) {
  m_parts.logcat.step();
  m_parts.bar.step();
  m_shell.step();
  m_settingsPage.step();
  m_config.step();
  HandOver::run(m_parts.bar.state(), m_parts.links, m_parts.bar.dispatcher());
  m_parts.plugins.tick();
  m_configAccess.tick(std::chrono::steady_clock::now());
  if (m_parts.plugins.takePagesChanged()) {
    m_shell.dispatch(
        integrated::PluginPagesChanged{m_parts.plugins.pageRefs()});
  }
  if (auto wanted = m_parts.plugins.takeWantedPage()) {
    m_shell.dispatch(integrated::PluginPagePicked{std::move(*wanted)});
  }
  m_parts.plugins.showPage(m_shell.state().page == integrated::PAGE_PLUGIN
                               ? std::optional(m_shell.state().pluginPage)
                               : std::nullopt);
  m_look.theme = menubar::MenuBarView::themeOf(
      m_parts.bar.state().theme, m_parts.window.systemPrefersDark());
  ui::Theme::apply(m_look.theme);
  m_after = {};
  const std::vector<integrated::RailPage> pages = m_parts.plugins.railPages();
  const std::optional<size_t> pressed = integrated::ShellView::draw(
      m_shell.state(), m_look, m_shell.dispatcher(), m_pages, i_buttons, pages);
  menubar::ChangeDeviceDialog::draw(m_parts.bar.state(), CHANGE_QUESTION,
                                    m_look, m_parts.bar.dispatcher());
  if (m_after.transfer) {
    m_config.asked(*m_after.transfer, m_parts.logcat.state().filters);
  }
  m_config.draw(m_look);
  return {.logcat = m_after, .pressed = pressed};
}

}  // namespace iv::apps
