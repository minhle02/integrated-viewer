#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <print>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "AppearancePart.h"
#include "AutoStart.h"
#include "BundledFonts.h"
#include "ConfigSettingsParts.h"
#include "ConfigWindow.h"
#include "CrashReport.h"
#include "DesktopConfigHost.h"
#include "DesktopDrop.h"
#include "DesktopHost.h"
#include "DesktopMirror.h"
#include "DesktopSystemCalls.h"
#include "DesktopTempSave.h"
#include "DesktopVolumes.h"
#include "ForkProcess.h"
#include "ForkStart.h"
#include "HandOver.h"
#include "IntegratedCatalog.h"
#include "IntegratedOptions.h"
#include "LayoutQuestion.h"
#include "LayoutSettings.h"
#include "LogcatLink.h"
#include "LogcatPart.h"
#include "LogcatPicture.h"
#include "MenuBarEffects.h"
#include "MirrorAlign.h"
#include "MirrorSourceChoice.h"
#include "PluginTempFiles.h"
#include "PruneTask.h"
#include "RemoteChips.h"
#include "ScrcpyLink.h"
#include "SecondDisplay.h"
#include "SetSeed.h"
#include "SettingsFolder.h"
#include "SettingsPageEffects.h"
#include "ShellEffects.h"
#include "TerminalLink.h"
#include "ThemeSettings.h"
#include "WindowConfigAccess.h"
#include "WindowLogAccess.h"
#include "WindowLogSources.h"
#include "WindowPicture.h"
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
#include "iv/logcat/ui/FilterDialog.h"
#include "iv/logcat/ui/LogcatWidgetView.h"
#include "iv/menubar/app/MenuBarSource.h"
#include "iv/menubar/app/MenuBarUpdate.h"
#include "iv/menubar/ui/ChangeDeviceDialog.h"
#include "iv/menubar/ui/MenuBarView.h"
#include "iv/mvu/Runtime.h"
#include "iv/platform/AdbLocator.h"
#include "iv/platform/CommandLine.h"
#include "iv/platform/DiskCacheStore.h"
#include "iv/platform/DiskFolderStore.h"
#include "iv/platform/DiskKvBackend.h"
#include "iv/platform/DiskTempFileStore.h"
#include "iv/platform/ExecutablePath.h"
#include "iv/platform/MappedFile.h"
#include "iv/platform/ProcessServerLauncher.h"
#include "iv/platform/ProgramLoop.h"
#include "iv/platform/RoutedFileSystem.h"
#include "iv/platform/StdFileSystem.h"
#include "iv/platform/ThreadPool.h"
#include "iv/plugin/core/DeviceChannels.h"
#include "iv/plugin/helper/HelperHub.h"
#include "iv/plugin/host/PanelSettings.h"
#include "iv/ports/FileRefs.h"
#include "iv/scrcpy/app/MirrorUpdate.h"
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

// How long a picture of the Logcat page then waits for its log.
constexpr std::chrono::seconds LOGCAT_PICTURE_PATIENCE{10};
// What a change of device asks while a widget is active.
constexpr const char* CHANGE_QUESTION =
    "Changing device will stop the scrcpy, shell, and logcat. Are you sure?";
// How long the mirrors and the terminal widget wait for a device, at the
// start, after the device went away, and when a layout brings them, before
// they start by themselves.
constexpr std::chrono::seconds AUTO_START_PATIENCE{30};
// How much shell output may wait for the screen.
constexpr size_t FEED_LIMIT = size_t{4} * 1024U * 1024U;
// A little over the 0.5 s that the settings wait after a change.
constexpr uint32_t SETTINGS_WAIT_MS = 510U;
constexpr uint32_t WINDOW_WIDTH = 1600U;
constexpr uint32_t WINDOW_HEIGHT = 1000U;

int32_t fail(const std::string_view i_message) {
  IV_LOG_ERROR("{}", i_message);
  std::println(stderr, "iv_integrated_desktop: {}", i_message);
  return EXIT_FAILURE;
}

// What is beside the program.
std::filesystem::path beside(const std::string_view i_name) {
  return platform::ExecutablePath::folder().value_or(".") / i_name;
}

// The scrcpy server file, whole. Empty if it is missing: a start then fails
// at the device, with its own words.
std::vector<std::byte> readServer() {
  const auto file = platform::MappedFile::open(beside(IV_SCRCPY_SERVER_FILE));
  if (!file) {
    IV_LOG_ERROR("the scrcpy server file is missing: {}", file.error().message);
    return {};
  }
  const auto bytes = (*file)->bytes();
  return {bytes.begin(), bytes.end()};
}

// One thread per core, but no more than 6, as the logcat viewer has it.
uint32_t workerCount() {
  return std::clamp(std::thread::hardware_concurrency(), 2U, 6U);
}

int32_t run(const Options& i_options) {
  // Declared before the window, which reads from them for as long as it lives.
  const auto fontFiles = apps::BundledFonts::open();
  if (!fontFiles) {
    return fail(fontFiles.error().message);
  }
  ui::WindowSettings settings;
  settings.title = apps::WindowTitle::of(i_options.title, "Integrated Viewer");
  settings.width = WINDOW_WIDTH;
  settings.height = WINDOW_HEIGHT;
  settings.visible = !i_options.screenshot;
  const auto window = ui::Window::create(settings);
  if (!window) {
    return fail(window.error().message);
  }
  ui::Window& screen = **window;
  const auto fonts = ui::Fonts::load(apps::BundledFonts::data(*fontFiles));
  if (!fonts) {
    return fail(fonts.error().message);
  }

  // Made once for the whole app, and before everything that uses them, as long
  // as it lives: the launcher, the devices, the mirrors' hub and the hub of the
  // other work on the devices.
  platform::ProcessServerLauncher launcher(platform::AdbLocator::find(
      i_options.adb, platform::AdbLocator::environment()));
  // The loop of the device features. It runs once they are made (see running),
  // and stops before they end.
  auto loop = platform::ProgramLoop::make();
  if (!loop) {
    return fail(loop.error().message);
  }
  device::AdbDeviceService devices((*loop)->router(), launcher,
                                   device::AdbTimes{});
  scrcpy::MirrorHub hub((*loop)->router(), readServer());
  adbdevicejobs::AdbDeviceJobsHub deviceJobs((*loop)->router());
  // The helpers of the plugins, as processes of this machine.
  plugin::HelperHub helpers((*loop)->router(), screen.waker());

  // The settings of the user, for the quick commands of the terminal, the
  // recent values of the log's quick filter, and the mode of the plugins'
  // panel. A picture neither reads nor changes them.
  std::optional<platform::DiskKvBackend> backend;
  std::optional<kvstorage::Store> store;
  if (!i_options.screenshot) {
    if (const auto folder = apps::SettingsFolder::of("default")) {
      backend.emplace(*folder);
      store.emplace(kvstorage::Store::open(*backend));
    } else {
      IV_LOG_WARNING("the settings are not kept: {}", folder.error().message);
    }
  }
  kvstorage::Store* const settingsStore = store ? &*store : nullptr;
  apps::ConfigSettingsParts::applyPending(settingsStore,
                                          {apps::LayoutSettings::part()});

  // The plugins of the window: those beside the program, then those of the
  // user, where a later one replaces an earlier one with the same name. They
  // reach the device that the menu bar chose, which is made later: until then,
  // there is none.
  // A pack is unpacked into plugin-cache in the settings folder.
  std::vector<std::filesystem::path> pluginFolders{beside("plugins")};
  std::filesystem::path packCache;
  if (const auto userFolder = apps::SettingsFolder::root()) {
    pluginFolders.push_back(*userFolder / "plugins");
    packCache = *userFolder / "plugin-cache";
  }
  if (i_options.plugins) {
    pluginFolders.push_back(*i_options.plugins);
  }
  const mvu::Runtime<menubar::MenuBarUpdate>* barOfPlugins = nullptr;
  apps::WindowPlugins plugins(
      std::move(pluginFolders), deviceJobs,
      {.serial = [&barOfPlugins]() -> std::optional<std::string> {
         return barOfPlugins != nullptr ? barOfPlugins->state().chosen
                                        : std::nullopt;
       },
       .wake = screen.waker(),
       .redrawWithin =
           [&screen](const uint32_t i_milliseconds) {
             screen.redrawWithin(i_milliseconds);
           },
       .packCache = std::move(packCache)},
      settingsStore);
  plugins.host().setProcessHelpers(&helpers);

  // Where the mirrors come from. A change stops both first. See
  // followMirrorSource.
  bool mirrorSourceChanged = false;
  apps::MirrorSourceChoice mirrorSource(
      settingsStore,
      [&plugins] {
        std::vector<apps::PluginMirror> offered;
        for (auto& source :
             plugins.host().sources(plugin::HELPER_SOURCE_MIRROR)) {
          offered.push_back({.value = std::move(source.value),
                             .title = std::move(source.title)});
        }
        return offered;
      },
      [&mirrorSourceChanged] { mirrorSourceChanged = true; });
  const auto setMirrorSource = [&] {
    plugins.host().setMirrorSource(
        mirrorSource.usesShared() ? mirrorSource.value() : std::string_view{});
  };
  setMirrorSource();

  // The two mirrors, each with a card of each plugin. Each panel keeps its own
  // choice. The second takes no display by itself: SecondDisplay gives it one.
  const std::filesystem::path decoder = beside(IV_OPENH264_FILE);
  DesktopMirror first(
      (*loop)->router(), hub, devices, screen, decoder, scrcpy::MirrorState{},
      MirrorPanel{.host = &plugins.host(), .settings = settingsStore},
      mirrorSource);
  DesktopMirror second(
      (*loop)->router(), hub, devices, screen, decoder,
      scrcpy::MirrorState{.displayId = std::nullopt, .takesBuiltIn = false},
      MirrorPanel{.host = &plugins.host(),
                  .slot = plugin::MIRROR_SLOT_SECOND,
                  .settings = settingsStore,
                  .section = plugin::PanelSettings::SECOND_SECTION},
      mirrorSource);

  // The terminal.
  terminal::Feed feed(FEED_LIMIT);
  terminal::ShellService shell((*loop)->router(), feed, screen.waker());
  terminal::TerminalEffects terminalEffects(shell, devices, feed,
                                            settingsStore);
  terminal::TerminalSource terminalSource(shell, devices, screen.waker());
  mvu::Runtime<terminal::TerminalUpdate> terminalRuntime(
      terminal::QuickSettings::read(settingsStore), terminalEffects,
      {terminalSource}, screen.waker());
  terminal::ScreenView screenView(
      feed, {.setClipboard =
                 [&screen](const std::string& i_text) {
                   screen.setClipboard(i_text);
                 },
             .redrawWithin =
                 [&screen](const uint32_t i_milliseconds) {
                   screen.redrawWithin(i_milliseconds);
                 },
             .wake = screen.waker(),
             .menuPaste = true});
  terminal::TerminalWidgetView terminalView(screenView);

  // The log: the files of the disk, and the captures of streams.
  platform::StdFileSystem diskFiles;
  const auto disk = std::make_unique<platform::RoutedFileSystem>();
  const std::filesystem::path capturesFolder = beside("temp-live-run");
  platform::DiskTempFileStore captures(capturesFolder, "logcat");
  logcat::CaptureService streamer((*loop)->router(), devices, captures,
                                  screen.waker());
  // After the last feature of the loop, so that the loop stops first.
  const platform::ProgramLoop::Running running = (*loop)->start();
  disk->route(ports::VOLUME_ID_FILES, diskFiles);
  disk->route(ports::VOLUME_ID_CAPTURES, captures);
  // The files that the helpers of the plugins write.
  const std::filesystem::path pluginFilesFolder = beside("temp-plugin");
  platform::DiskFolderStore pluginFiles(pluginFilesFolder);
  disk->route(ports::VOLUME_ID_TEMP, pluginFiles);
  // A picture of the window leaves no cache beside the files it shows.
  std::optional<platform::DiskCacheStore> caches;
  if (!i_options.screenshot) {
    caches.emplace();
  }
  platform::ThreadPool pool(workerCount());
  pool.post(std::make_unique<apps::PruneTask>(captures));
  apps::PluginTempFiles tempFiles(
      pluginFiles, pluginFilesFolder, pool, screen.poster(),
      desktop::DesktopTempSave::make(screen, pool, screen.poster()),
      plugins.host());
  tempFiles.prune();
  logcat::EngineSettings engineSettings;
  engineSettings.bufferCount = workerCount() + 1U;
  auto engine = bridge::LocalBridge::connect(
      logcat::Ports{*disk, pool, &streamer, caches ? &*caches : nullptr},
      engineSettings, screen.waker());
  // A new window is a new process of this program, with the same adb and the
  // same title.
  desktop::DesktopHost host(
      screen, desktop::ForkProcess::opener(i_options.adb, i_options.title));
  logcat::Volumes volumes;
  desktop::DesktopVolumes::addTo(volumes, pool, screen.poster(), &captures,
                                 capturesFolder);
  // The engine that the app sees: this one, or that of a source of a plugin.
  bridge::EngineSwitch engines(*engine, screen.waker());
  // The scans of the plugins go through it, beside the app.
  logcat::ScanGate gate(engines);
  logcat::LogcatEffects logcatEffects(gate, host, volumes, &host, &streamer,
                                      settingsStore);
  logcat::EngineSource engineSource(gate);
  logcat::StreamSource streamSource(streamer);
  mvu::Runtime<logcat::AppUpdate> logcatRuntime(
      logcat::AppSettings::read(settingsStore, apps::SetSeed::make()),
      logcatEffects, {engineSource, streamSource}, screen.waker());
  logcatRuntime.dispatch(logcat::AppStarted{volumes.specs()});
  const apps::WindowLogAccess logAccess(
      gate, plugins.host(),
      [&logcatRuntime]() -> const logcat::AppState& {
        return logcatRuntime.state();
      },
      [&logcatRuntime](logcat::AppMsg i_msg) {
        logcatRuntime.dispatch(std::move(i_msg));
      });
  // A fork goes on from the log of the window that opened it.
  const auto ticket =
      i_options.fork ? apps::ForkStart::read(*i_options.fork) : std::nullopt;
  if (ticket) {
    apps::ForkStart::check(*ticket, captures, pool, screen.poster(),
                           logcatRuntime.dispatcher());
  }
  logcat::LogcatWidgetMemory logcatMemory;
  // The Logcat page: the menu bar chooses its device and the theme.
  logcat::AppViewMemory pageMemory;
  pageMemory.offers = {.devices = true, .newWindow = true, .transfers = true};
  pageMemory.painter = &plugins.logPainter();
  logcatMemory.painter = &plugins.logPainter();
  pageMemory.suggester = &plugins.fieldSuggester();
  pageMemory.sideTabExtra = &plugins.logcatPanels();
  logcatMemory.suggester = &plugins.fieldSuggester();
  if (i_options.screenshot && i_options.colorTag) {
    pageMemory.filters.selected = 1U;  // so that its buttons show
  }
  if (i_options.filterDialog) {
    logcat::FilterDialog::openNew(pageMemory.filterDialog);
  }
  // The files of the command line, opened unless a picture shows their order.
  if (!i_options.files.empty()) {
    logcatRuntime.dispatch(logcat::ToFiles{logcat::FilesChosen{
        ports::FileRefs::of(ports::VOLUME_ID_FILES, i_options.files)}});
    if (!i_options.order) {
      logcatRuntime.dispatch(logcat::ToFiles{logcat::FilesOpenPressed{}});
    }
  }

  // The links, the menu bar and the window.
  apps::ScrcpyLink scrcpyLink(first.runtime());
  apps::TerminalLink terminalLink(terminalRuntime);
  apps::LogcatLink logcatLink(logcatRuntime);
  apps::ScrcpyLink secondLink(second.runtime());
  const std::array<apps::FeatureLink*, WIDGET_MAX> links{
      &scrcpyLink, &terminalLink, &logcatLink, &secondLink};
  apps::MenuBarEffects barEffects(links, &devices, settingsStore);
  // A fork window is for the log. The layout picked before, or the one of the
  // picture, and the alignments picked before. A picture reads no settings,
  // so its mirrors are in the middle.
  IntegratedState shellStart;
  shellStart.layout = i_options.screenshot
                          ? i_options.layout
                          : apps::LayoutSettings::read(settingsStore);
  shellStart.aligns = apps::LayoutSettings::readAligns(settingsStore);
  const bool forLog = ticket.has_value() || !i_options.files.empty();
  if (forLog) {
    shellStart.page = PAGE_LOGCAT;
  } else if (i_options.screenshot) {
    shellStart.page = i_options.page;
    shellStart.pluginPage = i_options.pluginPage;
  }
  // A picture shows the idle window, and a window for the log starts no
  // other feature: a fork, or one that opens files.
  apps::AutoStart autoStart(apps::AutoStart::widgetsOf(shellStart.layout),
                            !i_options.screenshot && !forLog,
                            apps::AutoStart::Clock::now(), AUTO_START_PATIENCE);
  menubar::MenuBarSource barSource(devices, screen.waker());
  menubar::MenuBarState barStart = apps::ForkStart::bar(ticket);
  // The theme picked before, or the one of the picture. Empty: the system's.
  if (const auto theme = i_options.screenshot
                             ? i_options.theme
                             : apps::ThemeSettings::read(settingsStore)) {
    barStart.theme = std::string(ui::Theme::palette(*theme).name);
  }
  mvu::Runtime<menubar::MenuBarUpdate> bar(std::move(barStart), barEffects,
                                           {barSource}, screen.waker());
  barOfPlugins = &bar;
  plugins.setConnectionEntries([&mirrorSource] {
    std::vector<options::OptionEntry> entries;
    if (mirrorSource.isOffered()) {
      entries.push_back(mirrorSource.entry());
    }
    return entries;
  });
  // The Appearance part of the settings page is the theme of the menu bar.
  plugins.setAppParts(
      {apps::AppearancePart::make([&bar] { return bar.state().theme; },
                                  [&bar](std::optional<std::string> i_name) {
                                    bar.dispatch(menubar::ThemePicked{
                                        std::move(i_name)});
                                  }),
       apps::LogcatPart::make(
           std::array{logcat::LOG_VIEW_KIND_PAGE, logcat::LOG_VIEW_KIND_WIDGET},
           [&logcatRuntime]() -> const logcat::AppState& {
             return logcatRuntime.state();
           },
           [&logcatRuntime](logcat::AppMsg i_msg) {
             logcatRuntime.dispatch(std::move(i_msg));
           })});
  // Export and import, with the parts of this window.
  desktop::DesktopConfigHost configHost(screen);
  apps::ConfigWindow config(
      apps::IntegratedCatalog::make(plugins, logcatRuntime, terminalRuntime),
      configHost, settingsStore, screen.waker());
  apps::WindowConfigAccess configAccess(
      config.catalog(), configHost, settingsStore, plugins.host(),
      {.settingsKept = [&config] { config.settingsKept(); },
       .redrawWithin =
           [&screen](const uint32_t i_milliseconds) {
             screen.redrawWithin(i_milliseconds);
           }});
  apps::SettingsPageEffects settingsEffects(plugins);
  mvu::Runtime<settingspage::SettingsPageUpdate> settingsPage(
      {}, settingsEffects, {}, screen.waker());
  settingspage::SettingsPageMemory settingsMemory;
  apps::ShellEffects shellEffects(links, settingsStore);
  mvu::Runtime<IntegratedUpdate> integrated(shellStart, shellEffects, {},
                                            screen.waker());
  // The logs that the plugins add.
  apps::WindowLogSources logSources(
      {.engines = engines,
       .host = plugins.host(),
       .tempFiles = tempFiles,
       .opensPaths = true,
       .read = [&logcatRuntime]() -> const logcat::AppState& {
         return logcatRuntime.state();
       },
       .send =
           [&logcatRuntime](logcat::AppMsg i_msg) {
             logcatRuntime.dispatch(std::move(i_msg));
           },
       .showLog =
           [&integrated] {
             if (!IntegratedUpdate::showsLog(integrated.state())) {
               integrated.dispatch(PagePicked{PAGE_LOGCAT});
             }
           },
       .wake = screen.waker()});
  // The dialog and the browser that the plugins reach, and their saves.
  const apps::WindowSystemAccess systemAccess(
      plugins.host(), desktop::DesktopSystemCalls::make(screen));
  logcatEffects.setSources(logSources);
  // The layout that AutoStart watches the widgets of.
  Layout watched = shellStart.layout;
  IntegratedViewMemory memory;
  ui::Look look;
  look.fonts = *fonts;

  // What the log asked for in the last frame, from the page that drew it.
  logcat::LogcatWidgetResult after;
  logcat::AppViewResult pageAfter;
  Widgets widgets;
  widgets.at(WIDGET_SCRCPY) = [&] {
    first.view().draw(
        first.runtime().state(), look, first.runtime().dispatcher(),
        apps::MirrorAlign::of(integrated.state().aligns.at(MIRROR_FIRST)));
  };
  widgets.at(WIDGET_TERMINAL) = [&] {
    if (const auto transfer = terminalView.draw(terminalRuntime.state(), look,
                                                terminalRuntime.dispatcher())) {
      apps::IntegratedCatalog::asked(config, *transfer);
    }
  };
  widgets.at(WIDGET_LOGCAT) = [&] {
    after = logcat::LogcatWidgetView::draw(
        logcatRuntime.state(), look, logcatMemory, logcatRuntime.dispatcher());
  };
  widgets.at(WIDGET_SCRCPY_2) = [&] {
    second.view().draw(
        second.runtime().state(), look, second.runtime().dispatcher(),
        apps::MirrorAlign::of(integrated.state().aligns.at(MIRROR_SECOND)));
  };
  // The View panel of each page: the layouts of the Integrated page, and the
  // alignment of its mirrors. Only a layout closes the panel.
  const std::array<menubar::ViewPanel, PAGE_MAX> panels{
      {{.draw =
            [&](const ui::Look& i_look) {
              const bool picked = LayoutPicker::draw(
                  integrated.state().layout, i_look, integrated.dispatcher());
              AlignPicker::draw(integrated.state(), i_look,
                                integrated.dispatcher());
              return picked;
            }},
       {.offReason = "The Logcat page has no view settings"},
       {.offReason = "The Settings page has no view settings"},
       {.offReason = "The page of a plugin has no view settings"}}};
  const std::string_view title =
      i_options.title ? std::string_view(*i_options.title) : std::string_view{};
  Pages pages{
      .bar =
          [&](const Page i_page) {
            menubar::MenuBarView::draw(
                {.state = bar.state(),
                 .title = title,
                 .view = &panels.at(i_page),
                 .remote = apps::RemoteChips::of(plugins.host())},
                look, bar.dispatcher());
          },
      .integrated =
          [&] {
            IntegratedView::draw(
                look, memory, LAYOUTS.at(integrated.state().layout), widgets);
          },
      .logcat =
          [&] {
            pageAfter =
                logcat::AppView::fill(logcatRuntime.state(), look, pageMemory,
                                      logcatRuntime.dispatcher());
          },
      .settings =
          [&] {
            const std::vector<settingspage::PluginRow> rows =
                plugins.pluginRows();
            if (const auto request = settingspage::SettingsPageView::draw(
                    {.state = settingsPage.state(),
                     .parts = plugins.catalog().parts(),
                     .appParts = plugins.appPartCount(),
                     .plugins = rows,
                     .configuration = true},
                    look, settingsMemory, settingsPage.dispatcher())) {
              config.asked(*request);
            }
          },
      .plugin =
          [&](const PluginPageRef& i_page) { plugins.drawPage(i_page, look); }};
  pages.banner = [&] { config.banner(look); };
  // Files and folders dropped on the log of the Logcat page.
  desktop::DesktopDrop drop(
      screen, pool,
      [&logcatRuntime](logcat::AppMsg i_msg) {
        logcatRuntime.dispatch(std::move(i_msg));
      },
      [&pageMemory] { pageMemory.sideTab = logcat::SIDE_TAB_EXPLORER; });
  // After a change of the source: what runs stops, then the helper of the
  // source before goes, and only then the new one is asked for its displays.
  const auto followMirrorSource = [&] {
    if (!std::exchange(mirrorSourceChanged, false)) {
      return;
    }
    for (DesktopMirror* const mirror : {&first, &second}) {
      mirror->runtime().dispatch(scrcpy::StopPressed{});
      mirror->runtime().step();
    }
    setMirrorSource();
    plugins.host().setAdbSourceOfMirror();
    for (DesktopMirror* const mirror : {&first, &second}) {
      mirror->runtime().dispatch(scrcpy::DisplaysAsked{});
    }
  };
  const std::function<void()> draw = [&] {
    followMirrorSource();
    first.runtime().step();
    second.runtime().step();
    terminalRuntime.step();
    logcatRuntime.step();
    logSources.poll();
    bar.step();
    integrated.step();
    settingsPage.step();
    config.step();
    apps::HandOver::run(bar.state(), links, bar.dispatcher());
    // After the mirrors' steps: the plugins see each mirror as it is now.
    plugins.tick();
    configAccess.tick(std::chrono::steady_clock::now());
    if (plugins.takePagesChanged()) {
      integrated.dispatch(PluginPagesChanged{plugins.pageRefs()});
    }
    if (auto wanted = plugins.takeWantedPage()) {
      integrated.dispatch(PluginPagePicked{std::move(*wanted)});
    }
    plugins.showPage(integrated.state().page == PAGE_PLUGIN
                         ? std::optional(integrated.state().pluginPage)
                         : std::nullopt);
    // The links are in the order of Widget, so the bits are the same.
    const WidgetSet active(bar.state().active.to_ulong());
    if (active != integrated.state().active) {
      integrated.dispatch(WidgetsActive{active});  // taken at the next step
    }
    const auto now = apps::AutoStart::Clock::now();
    if (integrated.state().layout != watched) {
      watched = integrated.state().layout;
      autoStart.watch(apps::AutoStart::widgetsOf(watched), now);
    }
    apps::SecondDisplay::run(first.runtime().state(), second.runtime().state(),
                             second.runtime().dispatcher());
    autoStart.run(bar.state(), links, bar.dispatcher(), now);
    look.theme = menubar::MenuBarView::themeOf(bar.state().theme,
                                               screen.systemPrefersDark());
    ui::Theme::apply(look.theme);
    after = {};
    pageAfter = {};
    const std::vector<RailPage> railPages = plugins.railPages();
    ShellView::draw(integrated.state(), look, integrated.dispatcher(), pages,
                    {}, railPages);
    menubar::ChangeDeviceDialog::draw(bar.state(), CHANGE_QUESTION, look,
                                      bar.dispatcher());
    const IntegratedState& shell = integrated.state();
    const std::string layoutQuestion =
        shell.pending ? apps::LayoutQuestion::of(
                            IntegratedUpdate::stopping(
                                shell, shell.pending.value_or(shell.layout)),
                            first.runtime().state(), second.runtime().state())
                      : std::string();
    ChangeLayoutDialog::draw(shell, layoutQuestion, look,
                             integrated.dispatcher());
    if (pageAfter.transfer) {
      config.asked(*pageAfter.transfer, logcatRuntime.state().filters);
    }
    config.draw(look);
    drop.draw(pageAfter.dropZone, look);
    if (after.filtersPressed) {
      pageMemory.sideTab = logcat::SIDE_TAB_FILTERS;
    }
    if (after.fullViewPressed || after.filtersPressed) {
      integrated.dispatch(PagePicked{PAGE_LOGCAT});
    }
  };

  int32_t code = EXIT_SUCCESS;
  if (i_options.screenshot) {
    const bool taken = desktop::WindowPicture::save(
        screen, bar, *i_options.screenshot, draw,
        [&] {
          return shellStart.page != PAGE_LOGCAT ||
                 LogcatPicture::setUp(screen, logcatRuntime, i_options, draw,
                                      std::chrono::steady_clock::now() +
                                          LOGCAT_PICTURE_PATIENCE);
        },
        "iv_integrated_desktop");
    code = taken ? EXIT_SUCCESS : EXIT_FAILURE;
  } else {
    const auto wake = screen.waker();
    while (screen.frame(draw)) {
      // When the next frame is due though nothing happens, if one is.
      std::optional<uint32_t> redrawIn;
      if (settingsStore != nullptr) {
        settingsStore->tick(std::chrono::steady_clock::now());
        if (settingsStore->hasPending()) {
          // A frame after the 0.5 s has the tick that writes it.
          redrawIn = SETTINGS_WAIT_MS;
        }
      }
      if (after.animating || pageAfter.animating) {
        wake();
      }
      for (const std::optional<double>& later :
           {after.redrawAfter, pageAfter.redrawAfter}) {
        if (later) {
          const auto wanted = static_cast<uint32_t>(*later * 1000.0) + 1U;
          redrawIn = std::min(redrawIn.value_or(wanted), wanted);
        }
      }
      if (redrawIn) {
        screen.redrawWithin(*redrawIn);
      }
    }
  }
  IV_LOG_INFO("run: ends with {}", code);
  if (settingsStore != nullptr) {
    settingsStore->flush();
  }
  engine.reset();  // the runtime, effects and source are done with it by now
  IV_LOG_INFO("run: the engine is gone");
  pool.shutdown();
  IV_LOG_INFO("run: the pool is shut down");
  return code;
}

}  // namespace
}  // namespace iv::integrated

// `int` appears only because the language requires it for main().
int main(const int argc, const char* const argv[]) {
  iv::integrated::CrashReport::install("iv_integrated_desktop");
  try {
    const std::vector<std::string> arguments =
        iv::platform::CommandLine::arguments({argv, argv + argc});
    const auto options = iv::integrated::OptionsParser::parse(arguments);
    if (options) {
      if (options->screenshot) {
        iv::integrated::CrashReport::quiet();
      }
      const int32_t code = iv::integrated::run(*options);
      // After run(): what it made is gone by now, whatever waits for it.
      IV_LOG_INFO("main: run is over with {}", code);
      return code;
    }
    std::fputs(
        "usage: iv_integrated_desktop [--adb PATH] [--fork TICKET] [--title "
        "TEXT]\n"
        "                             [--plugins FOLDER] [FILE...]\n"
        "       iv_integrated_desktop --screenshot OUT.png [dark|light|THEME]\n"
        "                             [--adb PATH]\n"
        "                             [--page integrated|logcat|settings|\n"
        "                                     plugin:NAME/ID]\n"
        "                             [--layout mirror-terminal-logcat|\n"
        "                                       two-mirrors-terminal|\n"
        "                                       two-mirrors|\n"
        "                                       two-mirrors-logcat]\n"
        "                             [select] [bookmark] [filter] [order]\n"
        "                             [stream] [pause] [--quick TEXT]\n"
        "                             [--search TEXT] [--color-tag TEXT]\n"
        "                             [--hide-tag TEXT] [--from TIME] [--to "
        "TIME]\n"
        "                             [--lines N] "
        "[FILE...]\n",
        stderr);
  } catch (const std::exception& error) {
    // fputs cannot throw, which logging might.
    std::fputs("iv_integrated_desktop: ", stderr);
    std::fputs(error.what(), stderr);
    std::fputs("\n", stderr);
  } catch (...) {
    std::fputs("iv_integrated_desktop: unknown error\n", stderr);
  }
  return EXIT_FAILURE;
}
