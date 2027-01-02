#include <emscripten/emscripten.h>
#include <emscripten/html5.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "AppearancePart.h"
#include "AutoStart.h"
#include "BrowserWorkerHelpers.h"
#include "BundledFonts.h"
#include "ConfigSettingsParts.h"
#include "ConfigWindow.h"
#include "ConnectionPart.h"
#include "FetchAssetSource.h"
#include "ForkStart.h"
#include "HandOver.h"
#include "IntegratedCatalog.h"
#include "LayoutQuestion.h"
#include "LayoutSettings.h"
#include "LogcatLink.h"
#include "LogcatPart.h"
#include "MenuBarEffects.h"
#include "MirrorAlign.h"
#include "MirrorSourceChoice.h"
#include "PluginTempFiles.h"
#include "PruneTask.h"
#include "RailButtons.h"
#include "ScrcpyLink.h"
#include "SecondDisplay.h"
#include "SetSeed.h"
#include "SettingsPageEffects.h"
#include "ShellEffects.h"
#include "TerminalLink.h"
#include "ThemeSettings.h"
#include "WebConfigHost.h"
#include "WebDrop.h"
#include "WebHost.h"
#include "WebMirror.h"
#include "WebSystemCalls.h"
#include "WebTempSave.h"
#include "WebVolumes.h"
#include "WindowConfigAccess.h"
#include "WindowLogAccess.h"
#include "WindowLogSources.h"
#include "WindowPlugins.h"
#include "WindowSystemAccess.h"
#include "WindowTitle.h"
#include "iv/adbdevicejobs/AdbDeviceJobsHub.h"
#include "iv/base/Error.h"
#include "iv/base/Log.h"
#include "iv/bridge/EngineSwitch.h"
#include "iv/bridge/LocalBridge.h"
#include "iv/device/AdbDeviceService.h"
#include "iv/integrated/app/IntegratedUpdate.h"
#include "iv/integrated/ui/AlignPicker.h"
#include "iv/integrated/ui/ChangeLayoutDialog.h"
#include "iv/integrated/ui/IntegratedView.h"
#include "iv/integrated/ui/LayoutPicker.h"
#include "iv/integrated/ui/ShellView.h"
#include "iv/kvstorage/Store.h"
#include "iv/logcat/app/AppSettings.h"
#include "iv/logcat/app/AppUpdate.h"
#include "iv/logcat/app/EngineSource.h"
#include "iv/logcat/app/LogcatEffects.h"
#include "iv/logcat/app/ScanGate.h"
#include "iv/logcat/app/StreamSource.h"
#include "iv/logcat/app/volumes/Volumes.h"
#include "iv/logcat/capture/CaptureService.h"
#include "iv/logcat/engine/EngineSettings.h"
#include "iv/logcat/ui/AppView.h"
#include "iv/logcat/ui/LogcatWidgetView.h"
#include "iv/menubar/app/MenuBarSource.h"
#include "iv/menubar/app/MenuBarUpdate.h"
#include "iv/menubar/ui/ChangeDeviceDialog.h"
#include "iv/menubar/ui/MenuBarView.h"
#include "iv/mvu/Runtime.h"
#include "iv/platform/BrowserDownload.h"
#include "iv/platform/BrowserFilePicker.h"
#include "iv/platform/BrowserFileSystem.h"
#include "iv/platform/BrowserKvBackend.h"
#include "iv/platform/BrowserNav.h"
#include "iv/platform/BrowserReactor.h"
#include "iv/platform/BrowserWindow.h"
#include "iv/platform/MappedFile.h"
#include "iv/platform/OpfsCacheStore.h"
#include "iv/platform/OpfsFolderStore.h"
#include "iv/platform/OpfsTempFileStore.h"
#include "iv/platform/PageTitle.h"
#include "iv/platform/PickedFiles.h"
#include "iv/platform/ProgramLoop.h"
#include "iv/platform/RoutedFileSystem.h"
#include "iv/platform/ThreadPool.h"
#include "iv/plugin/core/DeviceChannels.h"
#include "iv/plugin/host/PanelSettings.h"
#include "iv/ports/DeviceService.h"
#include "iv/ports/FileRefs.h"
#include "iv/scrcpy/app/MirrorUpdate.h"
#include "iv/scrcpy/web/BrowserSharedMirror.h"
#include "iv/settingspage/app/SettingsPageUpdate.h"
#include "iv/settingspage/ui/SettingsPageView.h"
#include "iv/terminal/app/QuickSettings.h"
#include "iv/terminal/app/TerminalEffects.h"
#include "iv/terminal/app/TerminalSource.h"
#include "iv/terminal/app/TerminalUpdate.h"
#include "iv/terminal/core/Feed.h"
#include "iv/terminal/session/ShellService.h"
#include "iv/terminal/ui/TerminalWidgetView.h"
#include "iv/ui/Fonts.h"
#include "iv/ui/Theme.h"
#include "iv/ui/Window.h"

namespace iv::integrated {
namespace {

// What a change of device asks while a widget is active.
constexpr const char* CHANGE_QUESTION =
    "Changing device will stop the scrcpy, shell, and logcat. Are you sure?";
// How long the mirrors and the terminal widget wait for a device, at the
// start, after the device went away, and when a layout brings them, before
// they start by themselves.
constexpr std::chrono::seconds AUTO_START_PATIENCE{30};
// How much shell output may wait for the screen.
constexpr size_t FEED_LIMIT = size_t{4} * 1024U * 1024U;
// A frame this long after a change of the settings writes them.
constexpr uint32_t SETTINGS_WAIT_MS = 600U;
// The window of Dear ImGui that holds the pictures of the mirrors.
constexpr const char* VIEWER_WINDOW = "integrated";
// The key of the fork ticket in the address: integrated-web/#fork=<ticket>.
constexpr const char* FORK_KEY = "fork";
// The folders of the page's private file system, as the logcat page has them,
// so that both pages share their captures.
constexpr const char* CAPTURES_FOLDER = "temp-live-run";
constexpr const char* SAVES_FOLDER = "temp-save";
constexpr const char* PLUGIN_FILES_FOLDER = "temp-plugin";
// The files made for downloads cannot be removed as the browser takes them,
// as it is not known when it is done: they go at a later start.
constexpr std::chrono::hours SAVES_KEPT{24};

// fputs is used because it cannot throw. The page shows what is printed.
void report(const char* const i_message) {
  try {
    IV_LOG_FATAL("{}", i_message);
  } catch (...) {
    // Logging might throw. fputs is the path that cannot.
    std::fputs("(not logged) ", stderr);
  }
  std::fputs("iv_integrated_web: ", stderr);
  std::fputs(i_message, stderr);
  std::fputs("\n", stderr);
}

// The devices of a page that has no window.ivAdbHost: there are none, and the
// views say why.
class NoDevices final : public ports::DeviceService {
 public:
  void watch(ports::DeviceListener& i_listener) override {
    i_listener.devicesChanged(
        {{},
         base::Error{base::ERROR_CODE_IO,
                     "This page has no devices: it has no window.ivAdbHost."}});
  }
  void unwatch(ports::DeviceListener& /*i_listener*/) override {}
  void retry() override {}
};

// The scrcpy server file, whole. Empty if it is missing: a start then fails
// at the device, with its own words.
std::vector<std::byte> readServer() {
  const auto file = platform::MappedFile::open(IV_SCRCPY_SERVER_PATH);
  if (!file) {
    IV_LOG_ERROR("the scrcpy server file is missing: {}", file.error().message);
    return {};
  }
  const auto bytes = (*file)->bytes();
  return {bytes.begin(), bytes.end()};
}

// As on desktop. These are started before main(), so the count of threads in
// CMakeLists.txt follows this.
uint32_t workerCount() {
  return std::clamp(std::thread::hardware_concurrency(), 2U, 6U);
}

// The menu bar at the start: as the fork ticket has it, with the theme
// picked before. No theme: the theme of the system.
menubar::MenuBarState barStart(
    const std::optional<logcat::ForkTicket>& i_ticket,
    const kvstorage::Store& i_settings) {
  menubar::MenuBarState state = apps::ForkStart::bar(i_ticket);
  if (const auto theme = apps::ThemeSettings::read(&i_settings)) {
    state.theme = std::string(ui::Theme::palette(*theme).name);
  }
  return state;
}

// The shell at the start, with the layout and the alignments picked before. A
// fork tab is for the log.
IntegratedState shellStart(const std::optional<logcat::ForkTicket>& i_ticket,
                           const kvstorage::Store& i_settings) {
  IntegratedState state;
  state.layout = apps::LayoutSettings::read(&i_settings);
  state.aligns = apps::LayoutSettings::readAligns(&i_settings);
  if (i_ticket) {
    state.page = PAGE_LOGCAT;
  }
  return state;
}

// Removes the caches no tab holds. It runs once, at the start, on the pool,
// since the main thread may not wait for the browser.
class ClearCachesTask final : public ports::Task {
 public:
  explicit ClearCachesTask(platform::OpfsCacheStore& i_caches)
      : m_caches(i_caches) {}

  ports::TaskPriority priority() const override {
    return ports::TASK_PRIORITY_LOW;
  }
  void run() noexcept override {
    try {
      m_caches.removeAll();
    } catch (...) {
      // They are tried again at the next start.
      std::fputs("iv: old captures stay until the next start\n", stderr);
    }
  }

 private:
  platform::OpfsCacheStore& m_caches;
};

class WebApp;

// The page is the app, which is never destroyed, so the pointer is always good.
// `int` is the type of the event number in the callbacks' signatures.
bool onVisibility(int i_eventType,
                  const EmscriptenVisibilityChangeEvent* i_event, void* o_app);
const char* onBeforeUnload(int i_eventType, const void* i_reserved,
                           void* o_app);

// The page is the app, which is never destroyed. The members are in the order
// that they are made, and go in the reverse of it.
class WebApp {
 public:
  static std::expected<std::unique_ptr<WebApp>, base::Error> create() {
    auto fontFiles = apps::BundledFonts::open();
    if (!fontFiles) {
      return std::unexpected(fontFiles.error());
    }
    // The site sets the title before the page starts.
    std::optional<std::string> title = platform::PageTitle::read();
    ui::WindowSettings settings;
    settings.title = apps::WindowTitle::of(title, "Integrated Viewer");
    settings.fillPage = true;
    auto window = ui::Window::create(settings);
    if (!window) {
      return std::unexpected(window.error());
    }
    const auto fonts = ui::Fonts::load(apps::BundledFonts::data(*fontFiles));
    if (!fonts) {
      return std::unexpected(fonts.error());
    }
    // Not make_unique, since the constructor is private.
    return std::unique_ptr<WebApp>(new WebApp(
        std::move(*fontFiles), std::move(*window), *fonts, std::move(title)));
  }

  void tick() {
    const auto draw = [this] {
      m_first.runtime().step();
      m_second.runtime().step();
      m_terminalRuntime.step();
      m_logcatRuntime.step();
      m_logSources.poll();
      m_bar.step();
      m_integrated.step();
      m_settingsPage.step();
      m_config.step();
      apps::HandOver::run(m_bar.state(), m_links, m_bar.dispatcher());
      // After the mirrors' steps: the plugins see each mirror as it is now.
      m_plugins.tick();
      m_configAccess.tick(std::chrono::steady_clock::now());
      if (m_plugins.takePagesChanged()) {
        m_integrated.dispatch(PluginPagesChanged{m_plugins.pageRefs()});
      }
      if (auto wanted = m_plugins.takeWantedPage()) {
        m_integrated.dispatch(PluginPagePicked{std::move(*wanted)});
      }
      m_plugins.showPage(m_integrated.state().page == PAGE_PLUGIN
                             ? std::optional(m_integrated.state().pluginPage)
                             : std::nullopt);
      // The links are in the order of Widget, so the bits are the same.
      const WidgetSet active(m_bar.state().active.to_ulong());
      if (active != m_integrated.state().active) {
        m_integrated.dispatch(WidgetsActive{active});  // taken at the next step
      }
      const auto now = apps::AutoStart::Clock::now();
      if (m_integrated.state().layout != m_watched) {
        m_watched = m_integrated.state().layout;
        m_autoStart.watch(apps::AutoStart::widgetsOf(m_watched), now);
      }
      apps::SecondDisplay::run(m_first.runtime().state(),
                               m_second.runtime().state(),
                               m_second.runtime().dispatcher());
      m_autoStart.run(m_bar.state(), m_links, m_bar.dispatcher(), now);
      m_look.theme = menubar::MenuBarView::themeOf(
          m_bar.state().theme, m_window->systemPrefersDark());
      ui::Theme::apply(m_look.theme);
      m_after = {};
      m_pageAfter = {};
      // The buttons that the site added. A frame is drawn after each change.
      const std::vector<platform::NavButton>& siteButtons = m_nav.buttons();
      m_railButtons = apps::RailButtons::of(siteButtons);
      const std::optional<size_t> pressed = ShellView::draw(
          m_integrated.state(), m_look, m_integrated.dispatcher(), m_pages,
          m_railButtons, m_plugins.railPages());
      menubar::ChangeDeviceDialog::draw(m_bar.state(), CHANGE_QUESTION, m_look,
                                        m_bar.dispatcher());
      const IntegratedState& shell = m_integrated.state();
      const std::string layoutQuestion =
          shell.pending
              ? apps::LayoutQuestion::of(
                    IntegratedUpdate::stopping(
                        shell, shell.pending.value_or(shell.layout)),
                    m_first.runtime().state(), m_second.runtime().state())
              : std::string();
      ChangeLayoutDialog::draw(shell, layoutQuestion, m_look,
                               m_integrated.dispatcher());
      if (m_pageAfter.transfer) {
        m_config.asked(*m_pageAfter.transfer, m_logcatRuntime.state().filters);
      }
      m_config.draw(m_look);
      m_drop.draw(m_pageAfter.dropZone, m_look);
      if (pressed && *pressed < siteButtons.size()) {
        m_pressedButton = siteButtons[*pressed].id;
      }
      // The pictures are over the canvas: each goes while another page is
      // shown, or while the layout has no place for it.
      const WidgetSet shown = IntegratedUpdate::widgetsOf(shell.layout);
      for (const auto& [mirror, widget] :
           {std::pair{&m_first, WIDGET_SCRCPY},
            std::pair{&m_second, WIDGET_SCRCPY_2}}) {
        if (shell.page == PAGE_INTEGRATED && shown.test(widget)) {
          mirror->screen().afterFrame();
        } else {
          mirror->screen().hide();
        }
      }
      if (m_after.filtersPressed) {
        m_pageMemory.sideTab = logcat::SIDE_TAB_FILTERS;
      }
      if (m_after.fullViewPressed || m_after.filtersPressed) {
        m_integrated.dispatch(PagePicked{PAGE_LOGCAT});
      }
    };
    m_window->frame(draw);  // never false: a page is not closed from within
    // After the frame, since the site's function may do anything.
    if (const std::optional<uint32_t> pressed =
            std::exchange(m_pressedButton, std::nullopt)) {
      platform::BrowserNav::press(*pressed);
    }
    m_store.tick(std::chrono::steady_clock::now());
    if (m_store.hasPending()) {
      m_window->redrawWithin(SETTINGS_WAIT_MS);
    }
    if (m_after.animating || m_pageAfter.animating) {
      m_window->waker()();
    }
    for (const std::optional<double>& later :
         {m_after.redrawAfter, m_pageAfter.redrawAfter}) {
      if (later) {
        m_window->redrawWithin(static_cast<uint32_t>(*later * 1000.0) + 1U);
      }
    }
  }

  void flushSettings() { m_store.flush(); }

 private:
  WebApp(apps::FontFiles i_fontFiles, std::unique_ptr<ui::Window> i_window,
         const ui::FontSet i_fonts, std::optional<std::string> i_title)
      : m_fontFiles(std::move(i_fontFiles)),
        m_window(std::move(i_window)),
        m_title(std::move(i_title).value_or(std::string())),
        // Taken out of the address at once, so that a reload is a plain page.
        m_ticket(browserTicket()),
        // Made once for the whole page: the devices and the mirrors' hub.
        // host.js has loaded the page's host, if it has one, before this.
        m_loop(platform::ProgramLoop::make().value()),
        m_devices(makeDevices()),
        m_hub(m_loop->router(), readServer()),
        m_deviceJobs(m_loop->router()),
        m_backend("iv:default:"),
        m_store(openSettings(m_backend)),
        // The buttons that the site added to the rail with window.ivNav.
        m_nav(m_window->waker()),
        m_workers(m_window->waker()),
        // The plugins of the page: those of the app, then those that the page
        // fetched before main. Their declared files are on the site; a pack
        // is unpacked into the page's file system. They reach the device that
        // the menu bar chose.
        m_plugins({"/plugins", "/user-plugins"}, m_deviceJobs,
                  {.serial = [this]() { return m_bar.state().chosen; },
                   .wake = m_window->waker(),
                   .redrawWithin =
                       [this](const uint32_t i_milliseconds) {
                         m_window->redrawWithin(i_milliseconds);
                       },
                   .packCache = "/plugin-cache",
                   // A fork goes on from the log of another tab: no plugin may
                   // open what the address of the page names.
                   .arguments = m_ticket ? "" : "/plugin-args"},
                  &m_store, std::make_unique<web::FetchAssetSource>()),
        // Before the mirrors, which ask it at each start.
        m_mirrorSource(&m_store, siteMirror(), [this] { leaveMirrors(); }),
        // The two mirrors, each with a card of each plugin. Each panel keeps
        // its own choice. The second takes no display by itself:
        // SecondDisplay gives it one.
        m_first(m_hub, *m_devices, *m_window, scrcpy::MirrorState{},
                VIEWER_WINDOW,
                MirrorPanel{.host = &m_plugins.host(), .settings = &m_store},
                m_mirrorSource),
        m_second(m_hub, *m_devices, *m_window,
                 scrcpy::MirrorState{.displayId = std::nullopt,
                                     .takesBuiltIn = false},
                 VIEWER_WINDOW,
                 MirrorPanel{.host = &m_plugins.host(),
                             .slot = plugin::MIRROR_SLOT_SECOND,
                             .settings = &m_store,
                             .section = plugin::PanelSettings::SECOND_SECTION},
                 m_mirrorSource),
        // The terminal.
        m_feed(FEED_LIMIT),
        m_shell(m_loop->router(), m_feed, m_window->waker()),
        m_terminalEffects(m_shell, *m_devices, m_feed, &m_store),
        m_terminalSource(m_shell, *m_devices, m_window->waker()),
        m_terminalRuntime(terminal::QuickSettings::read(&m_store),
                          m_terminalEffects, {m_terminalSource},
                          m_window->waker()),
        m_screenView(m_feed,
                     {.setClipboard =
                          [this](const std::string& i_text) {
                            m_window->setClipboard(i_text);
                          },
                      .redrawWithin =
                          [this](const uint32_t i_milliseconds) {
                            m_window->redrawWithin(i_milliseconds);
                          },
                      .wake = m_window->waker(),
                      // A browser gives its clipboard in a paste event only.
                      .menuPaste = false}),
        m_terminalView(m_screenView),
        // The log, in an engine of the page. The caches are cleared at the
        // start, as an earlier visit may have left some.
        m_caches("iv_cache"),
        m_pool(workerCount()),
        m_captures(CAPTURES_FOLDER, "logcat"),
        m_saves(SAVES_FOLDER, "save"),
        m_pluginFiles(PLUGIN_FILES_FOLDER, m_saves),
        m_tempFiles(
            m_pluginFiles, PLUGIN_FILES_FOLDER, m_pool, m_window->poster(),
            web::WebTempSave::make(m_pluginFiles,
                                   {m_saves, SAVES_FOLDER, m_download}, m_pool,
                                   m_window->poster(), m_window->waker()),
            m_plugins.host()),
        m_streamer(m_loop->router(), *m_devices, m_captures, m_window->waker()),
        m_running(m_loop->start()),
        m_picker(m_picked),
        m_pickedFiles(m_picked),
        m_host(
            [this](logcat::Host::FilesDone i_done) {
              // What the browser's chooser gives are the user's own files.
              m_picker.choose(
                  [done = std::move(i_done)](
                      const std::vector<std::filesystem::path>& i_paths) {
                    done(ports::FileRefs::of(ports::VOLUME_ID_FILES, i_paths));
                  });
            },
            *m_window,
            [](const std::string& i_ticket) {
              return platform::BrowserWindow::openPage(std::string(FORK_KEY) +
                                                       "=" + i_ticket);
            }),
        m_engines(makeEngine(), m_window->waker()),
        m_gate(m_engines),
        m_logcatEffects(m_gate, m_host, m_volumes, nullptr, &m_streamer,
                        &m_store),
        m_engineSource(m_gate),
        m_streamSource(m_streamer),
        m_logcatRuntime(startState(), m_logcatEffects,
                        {m_engineSource, m_streamSource}, m_window->waker()),
        m_logAccess(
            m_gate, m_plugins.host(),
            [this]() -> const logcat::AppState& {
              return m_logcatRuntime.state();
            },
            [this](logcat::AppMsg i_msg) {
              m_logcatRuntime.dispatch(std::move(i_msg));
            }),
        // The links, the menu bar and the window.
        m_scrcpyLink(m_first.runtime()),
        m_terminalLink(m_terminalRuntime),
        m_logcatLink(m_logcatRuntime),
        m_secondLink(m_second.runtime()),
        m_links{&m_scrcpyLink, &m_terminalLink, &m_logcatLink, &m_secondLink},
        m_barEffects(m_links, m_devices.get(), &m_store),
        m_watched(apps::LayoutSettings::read(&m_store)),
        // A fork tab is for the log.
        m_autoStart(apps::AutoStart::widgetsOf(m_watched), !m_ticket,
                    apps::AutoStart::Clock::now(), AUTO_START_PATIENCE),
        m_barSource(*m_devices, m_window->waker()),
        m_bar(barStart(m_ticket, m_store), m_barEffects, {m_barSource},
              m_window->waker()),
        m_shellEffects(m_links, &m_store),
        m_integrated(shellStart(m_ticket, m_store), m_shellEffects, {},
                     m_window->waker()),
        m_settingsEffects(m_plugins),
        m_settingsPage({}, m_settingsEffects, {}, m_window->waker()),
        // Export and import, with the parts of this window.
        m_configHost(*m_window),
        m_config(apps::IntegratedCatalog::make(m_plugins, m_logcatRuntime,
                                               m_terminalRuntime),
                 m_configHost, &m_store, m_window->waker()),
        m_configAccess(m_config.catalog(), m_configHost, &m_store,
                       m_plugins.host(),
                       {.settingsKept = [this] { m_config.settingsKept(); },
                        .redrawWithin =
                            [this](const uint32_t i_milliseconds) {
                              m_window->redrawWithin(i_milliseconds);
                            }}),
        m_drop(
            m_picked,
            [this](logcat::AppMsg i_msg) {
              m_logcatRuntime.dispatch(std::move(i_msg));
            },
            [this] { m_pageMemory.sideTab = logcat::SIDE_TAB_EXPLORER; },
            m_window->waker()),
        m_logSources(
            {.engines = m_engines,
             .host = m_plugins.host(),
             .tempFiles = m_tempFiles,
             .read = [this]() -> const logcat::AppState& {
               return m_logcatRuntime.state();
             },
             .send =
                 [this](logcat::AppMsg i_msg) {
                   m_logcatRuntime.dispatch(std::move(i_msg));
                 },
             .showLog =
                 [this] {
                   if (!IntegratedUpdate::showsLog(m_integrated.state())) {
                     m_integrated.dispatch(PagePicked{PAGE_LOGCAT});
                   }
                 },
             .wake = m_window->waker()}),
        m_systemAccess(m_plugins.host(), web::WebSystemCalls::make()) {
    m_plugins.host().setWorkerHelpers(&m_workers);
    m_logcatEffects.setSources(m_logSources);
    m_look.fonts = i_fonts;
    if (!WebMirror::hasDecoder()) {
      IV_LOG_ERROR("this browser has no VideoDecoder");
    }
    // The captures, saved as a download.
    web::WebVolumes::addCaptures(m_volumes, m_captures, CAPTURES_FOLDER,
                                 {m_saves, SAVES_FOLDER, m_download}, m_pool,
                                 m_window->poster(), m_window->waker());
    m_logcatRuntime.dispatch(logcat::AppStarted{m_volumes.specs()});
    // A fork goes on from the log of the tab that opened it.
    if (m_ticket) {
      apps::ForkStart::check(*m_ticket, m_captures, m_pool, m_window->poster(),
                             m_logcatRuntime.dispatcher());
    }
    // The Logcat page: the menu bar chooses its device and the theme.
    m_pageMemory.offers = {
        .devices = true, .newWindow = true, .transfers = true};
    m_pageMemory.painter = &m_plugins.logPainter();
    m_logcatMemory.painter = &m_plugins.logPainter();
    m_pageMemory.suggester = &m_plugins.fieldSuggester();
    m_pageMemory.sideTabExtra = &m_plugins.logcatPanels();
    m_logcatMemory.suggester = &m_plugins.fieldSuggester();
    // The View panel of each page: the layouts of the Integrated page, and the
    // alignment of its mirrors. Only a layout closes the panel.
    m_panels = {{{.draw =
                      [this](const ui::Look& i_look) {
                        const bool picked = LayoutPicker::draw(
                            m_integrated.state().layout, i_look,
                            m_integrated.dispatcher());
                        AlignPicker::draw(m_integrated.state(), i_look,
                                          m_integrated.dispatcher());
                        return picked;
                      }},
                 {.offReason = "The Logcat page has no view settings"},
                 {.offReason = "The Settings page has no view settings"},
                 {.offReason = "The page of a plugin has no view settings"}}};
    m_pages.bar = [this](const Page i_page) {
      menubar::MenuBarView::draw({.state = m_bar.state(),
                                  .title = m_title,
                                  .view = &m_panels.at(i_page)},
                                 m_look, m_bar.dispatcher());
    };
    m_pages.integrated = [this] {
      IntegratedView::draw(m_look, m_memory,
                           LAYOUTS.at(m_integrated.state().layout), m_widgets);
    };
    m_pages.logcat = [this] {
      m_pageAfter =
          logcat::AppView::fill(m_logcatRuntime.state(), m_look, m_pageMemory,
                                m_logcatRuntime.dispatcher());
    };
    // The Appearance part of the settings page is the theme of the menu bar.
    std::vector<options::OptionPart> parts{
        apps::AppearancePart::make(
            [this] { return m_bar.state().theme; },
            [this](std::optional<std::string> i_name) {
              m_bar.dispatch(menubar::ThemePicked{std::move(i_name)});
            }),
        apps::LogcatPart::make(
            std::array{logcat::LOG_VIEW_KIND_PAGE,
                       logcat::LOG_VIEW_KIND_WIDGET},
            [this]() -> const logcat::AppState& {
              return m_logcatRuntime.state();
            },
            [this](logcat::AppMsg i_msg) {
              m_logcatRuntime.dispatch(std::move(i_msg));
            })};
    if (m_mirrorSource.isOffered()) {
      options::OptionPart connection{
          .id = std::string(apps::ConnectionPart::ID),
          .title = "Connection",
          .entries = {}};
      connection.entries.push_back(m_mirrorSource.entry());
      parts.push_back(std::move(connection));
    }
    m_plugins.setAppParts(std::move(parts));
    m_pages.settings = [this] {
      const std::vector<settingspage::PluginRow> rows = m_plugins.pluginRows();
      if (const auto request = settingspage::SettingsPageView::draw(
              {.state = m_settingsPage.state(),
               .parts = m_plugins.catalog().parts(),
               .appParts = m_plugins.appPartCount(),
               .plugins = rows,
               .configuration = true},
              m_look, m_settingsMemory, m_settingsPage.dispatcher())) {
        m_config.asked(*request);
      }
    };
    m_pages.banner = [this] { m_config.banner(m_look); };
    m_pages.plugin = [this](const PluginPageRef& i_page) {
      m_plugins.drawPage(i_page, m_look);
    };
    m_pool.post(std::make_unique<apps::PruneTask>(m_captures));
    m_pool.post(std::make_unique<apps::PruneTask>(m_saves, SAVES_KEPT));
    m_pool.post(std::make_unique<ClearCachesTask>(m_caches));
    m_tempFiles.prune();
    m_widgets.at(WIDGET_SCRCPY) = [this] {
      m_first.view().draw(
          m_first.runtime().state(), m_look, m_first.runtime().dispatcher(),
          apps::MirrorAlign::of(m_integrated.state().aligns.at(MIRROR_FIRST)));
    };
    m_widgets.at(WIDGET_TERMINAL) = [this] {
      if (const auto transfer =
              m_terminalView.draw(m_terminalRuntime.state(), m_look,
                                  m_terminalRuntime.dispatcher())) {
        apps::IntegratedCatalog::asked(m_config, *transfer);
      }
    };
    m_widgets.at(WIDGET_LOGCAT) = [this] {
      m_after = logcat::LogcatWidgetView::draw(m_logcatRuntime.state(), m_look,
                                               m_logcatMemory,
                                               m_logcatRuntime.dispatcher());
    };
    m_widgets.at(WIDGET_SCRCPY_2) = [this] {
      m_second.view().draw(
          m_second.runtime().state(), m_look, m_second.runtime().dispatcher(),
          apps::MirrorAlign::of(m_integrated.state().aligns.at(MIRROR_SECOND)));
    };
    // The settings are written when the page is hidden or closed: there may be
    // no later frame.
    emscripten_set_visibilitychange_callback(this, false, onVisibility);
    emscripten_set_beforeunload_callback(this, onBeforeUnload);
  }

  std::unique_ptr<ports::DeviceService> makeDevices() {
    if (platform::BrowserReactor::isOffered()) {
      return std::make_unique<device::AdbDeviceService>(m_loop->router(),
                                                        device::AdbTimes{});
    }
    return std::make_unique<NoDevices>();
  }

  // The shared mirror of the page, which host.js set before this.
  static std::optional<apps::SiteMirror> siteMirror() {
    auto offer = scrcpy::BrowserSharedMirror::offer();
    if (!offer) {
      return std::nullopt;
    }
    return apps::SiteMirror{.title = std::move(offer->title),
                            .isDefault = offer->isDefault};
  }

  // The mirrors get another source: what runs stops, and the displays are
  // those that the new source gives.
  void leaveMirrors() {
    for (WebMirror* const mirror : {&m_first, &m_second}) {
      mirror->runtime().dispatch(scrcpy::StopPressed{});
      mirror->runtime().dispatch(scrcpy::DisplaysAsked{});
    }
  }

  // The ticket of the tab that opened this one, if one did.
  static std::optional<logcat::ForkTicket> browserTicket() {
    const auto text = platform::BrowserWindow::takeFragment(FORK_KEY);
    return text ? apps::ForkStart::read(*text) : std::nullopt;
  }

  // Makes the engine, and gives it for the switch to hold.
  logcat::Engine& makeEngine() {
    m_files.route(ports::VOLUME_ID_FILES, m_pickedFiles);
    m_files.route(ports::VOLUME_ID_CAPTURES, m_captures);
    m_files.route(ports::VOLUME_ID_TEMP, m_pluginFiles);
    logcat::EngineSettings settings;
    settings.bufferCount = workerCount() + 1U;
    m_engine = bridge::LocalBridge::connect(
        logcat::Ports{m_files, m_pool, &m_streamer, &m_caches}, settings,
        m_window->waker());
    return *m_engine;
  }

  logcat::AppState startState() {
    return logcat::AppSettings::read(&m_store, apps::SetSeed::make());
  }

  // The settings, with those of an import that waited for this start.
  static kvstorage::Store openSettings(ports::KvBackend& i_backend) {
    kvstorage::Store store = kvstorage::Store::open(i_backend);
    apps::ConfigSettingsParts::applyPending(&store,
                                            {apps::LayoutSettings::part()});
    return store;
  }

  apps::FontFiles m_fontFiles;  // Dear ImGui reads them as long as it lives
  std::unique_ptr<ui::Window> m_window;
  std::string m_title;  // at the left end of the menu bar; empty: none
  std::optional<logcat::ForkTicket> m_ticket;
  // The loop of the device features, on this thread. It runs once they are
  // made (see m_running), and stops before they end.
  std::unique_ptr<platform::ProgramLoop> m_loop;
  std::unique_ptr<ports::DeviceService> m_devices;
  scrcpy::MirrorHub m_hub;
  adbdevicejobs::AdbDeviceJobsHub m_deviceJobs;
  platform::BrowserKvBackend m_backend;
  kvstorage::Store m_store;
  platform::BrowserNav m_nav;
  std::vector<integrated::RailButton> m_railButtons;  // of the last frame
  std::optional<uint32_t> m_pressedButton;            // of the last frame

  // The helpers of the plugins, as Workers of the page: before the plugins.
  web::BrowserWorkerHelpers m_workers;
  // Before the mirrors, which give it their channels. The menu bar, whose
  // device it reaches, is made later: the plugins call it from the first frame.
  apps::WindowPlugins m_plugins;
  apps::MirrorSourceChoice m_mirrorSource;
  // The first video is made first, so it is iv-video-1.
  WebMirror m_first;
  WebMirror m_second;

  terminal::Feed m_feed;
  terminal::ShellService m_shell;
  terminal::TerminalEffects m_terminalEffects;
  terminal::TerminalSource m_terminalSource;
  mvu::Runtime<terminal::TerminalUpdate> m_terminalRuntime;
  terminal::ScreenView m_screenView;
  terminal::TerminalWidgetView m_terminalView;

  platform::OpfsCacheStore m_caches;
  platform::ThreadPool m_pool;
  platform::OpfsTempFileStore m_captures;
  platform::OpfsTempFileStore m_saves;  // the files that are downloaded
  platform::BrowserDownload m_download;
  // The files that the helpers of the plugins write, on the thread of m_saves.
  platform::OpfsFolderStore m_pluginFiles;
  apps::PluginTempFiles m_tempFiles;
  logcat::CaptureService m_streamer;
  // After the last feature of the loop, so that the loop stops first.
  platform::ProgramLoop::Running m_running;
  platform::PickedFiles m_picked;
  platform::BrowserFilePicker m_picker;
  platform::BrowserFileSystem m_pickedFiles;
  platform::RoutedFileSystem m_files;
  // Last of what it uses, and before what holds a reference to it.
  std::unique_ptr<logcat::Engine> m_engine;
  web::WebHost m_host;
  logcat::Volumes m_volumes;  // filled before anything is asked of them
  // The engine that the app sees: this one, or that of a source of a plugin.
  bridge::EngineSwitch m_engines;
  // The scans of the plugins go through it, beside the app.
  logcat::ScanGate m_gate;
  logcat::LogcatEffects m_logcatEffects;
  logcat::EngineSource m_engineSource;
  logcat::StreamSource m_streamSource;
  mvu::Runtime<logcat::AppUpdate> m_logcatRuntime;
  apps::WindowLogAccess m_logAccess;
  logcat::LogcatWidgetMemory m_logcatMemory;
  logcat::LogcatWidgetResult m_after;  // of the last frame drawn
  logcat::AppViewMemory m_pageMemory;
  logcat::AppViewResult m_pageAfter;  // of the last frame drawn

  apps::ScrcpyLink m_scrcpyLink;
  apps::TerminalLink m_terminalLink;
  apps::LogcatLink m_logcatLink;
  apps::ScrcpyLink m_secondLink;
  std::array<apps::FeatureLink*, WIDGET_MAX> m_links;
  apps::MenuBarEffects m_barEffects;
  Layout m_watched;  // the layout that AutoStart watches the widgets of
  apps::AutoStart m_autoStart;
  menubar::MenuBarSource m_barSource;
  mvu::Runtime<menubar::MenuBarUpdate> m_bar;
  apps::ShellEffects m_shellEffects;
  mvu::Runtime<IntegratedUpdate> m_integrated;
  apps::SettingsPageEffects m_settingsEffects;
  mvu::Runtime<settingspage::SettingsPageUpdate> m_settingsPage;
  apps::WebConfigHost m_configHost;
  apps::ConfigWindow m_config;
  apps::WindowConfigAccess m_configAccess;
  // Files and folders dropped on the log of the Logcat page.
  web::WebDrop m_drop;
  // The logs that the plugins add.
  apps::WindowLogSources m_logSources;
  apps::WindowSystemAccess m_systemAccess;
  settingspage::SettingsPageMemory m_settingsMemory;
  IntegratedViewMemory m_memory;
  Widgets m_widgets;
  std::array<menubar::ViewPanel, PAGE_MAX> m_panels;
  Pages m_pages;
  ui::Look m_look;
};

bool onVisibility(const int /*eventType*/,
                  const EmscriptenVisibilityChangeEvent* const i_event,
                  void* const o_app) {
  if (i_event->hidden) {
    static_cast<WebApp*>(o_app)->flushSettings();
  }
  return false;
}

const char* onBeforeUnload(const int /*eventType*/,
                           const void* const /*reserved*/, void* const o_app) {
  static_cast<WebApp*>(o_app)->flushSettings();
  return nullptr;  // no question to the user
}

void tick(void* const o_app) {
  // Nothing may escape into the browser's loop.
  try {
    static_cast<WebApp*>(o_app)->tick();
  } catch (const std::exception& error) {
    report(error.what());
  } catch (...) {
    report("unknown error");
  }
}

int32_t run() {
  auto app = WebApp::create();
  if (!app) {
    report(app.error().message.c_str());
    return EXIT_FAILURE;
  }
  // 0 is one call per animation frame. false lets main() return, and the app,
  // given up here, lives as long as the page.
  emscripten_set_main_loop_arg(tick, app->release(), 0, false);
  return EXIT_SUCCESS;
}

}  // namespace
}  // namespace iv::integrated

// `int` appears only because the language requires it for main().
int main() {
  // Nothing may escape main().
  try {
    return iv::integrated::run();
  } catch (const std::exception& error) {
    iv::integrated::report(error.what());
  } catch (...) {
    iv::integrated::report("unknown error");
  }
  return EXIT_FAILURE;
}
