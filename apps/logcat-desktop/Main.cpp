#include <algorithm>
#include <array>
#include <chrono>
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

#include "BundledFonts.h"
#include "ConfigSettingsParts.h"
#include "CrashReport.h"
#include "DesktopConfigHost.h"
#include "DesktopDrop.h"
#include "DesktopHost.h"
#include "DesktopSystemCalls.h"
#include "DesktopTempSave.h"
#include "DesktopVolumes.h"
#include "ForkProcess.h"
#include "ForkStart.h"
#include "IntegratedOptions.h"
#include "LogcatLink.h"
#include "LogcatPicture.h"
#include "LogcatShell.h"
#include "MenuBarEffects.h"
#include "PluginTempFiles.h"
#include "PruneTask.h"
#include "SetSeed.h"
#include "SettingsFolder.h"
#include "ThemeSettings.h"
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
#include "iv/logcat/ui/FilterDialog.h"
#include "iv/menubar/app/MenuBarSource.h"
#include "iv/menubar/app/MenuBarUpdate.h"
#include "iv/mvu/Runtime.h"
#include "iv/platform/AdbLocator.h"
#include "iv/platform/CommandLine.h"
#include "iv/platform/DiskCacheStore.h"
#include "iv/platform/DiskFolderStore.h"
#include "iv/platform/DiskKvBackend.h"
#include "iv/platform/DiskTempFileStore.h"
#include "iv/platform/ExecutablePath.h"
#include "iv/platform/ProcessServerLauncher.h"
#include "iv/platform/ProgramLoop.h"
#include "iv/platform/RoutedFileSystem.h"
#include "iv/platform/StdFileSystem.h"
#include "iv/platform/ThreadPool.h"
#include "iv/plugin/helper/HelperHub.h"
#include "iv/ports/FileRefs.h"
#include "iv/ui/Fonts.h"
#include "iv/ui/Theme.h"
#include "iv/ui/Window.h"

namespace iv::integrated {
namespace {

// How long a picture of the Logcat page then waits for its log.
constexpr std::chrono::seconds LOGCAT_PICTURE_PATIENCE{10};
// A little over the 0.5 s that the settings wait after a change.
constexpr uint32_t SETTINGS_WAIT_MS = 510U;
constexpr uint32_t WINDOW_WIDTH = 1600U;
constexpr uint32_t WINDOW_HEIGHT = 1000U;

int32_t fail(const std::string_view i_message) {
  IV_LOG_ERROR("{}", i_message);
  std::println(stderr, "iv_logcat_desktop: {}", i_message);
  return EXIT_FAILURE;
}

// What is beside the program.
std::filesystem::path beside(const std::string_view i_name) {
  return platform::ExecutablePath::folder().value_or(".") / i_name;
}

// One thread per core, but no more than 6.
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
  settings.title = apps::WindowTitle::of(i_options.title, "Logcat Viewer");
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
  // Made once for the whole app, and before everything that uses them, as long
  // as it lives: the launcher, the devices and the hub of the plugins' work on
  // them.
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
  adbdevicejobs::AdbDeviceJobsHub deviceJobs((*loop)->router());
  // The helpers of the plugins, as processes of this machine.
  plugin::HelperHub helpers((*loop)->router(), screen.waker());

  // The settings of the user: the theme, the recent values of the log's quick
  // filter and the plugins' options. The integrated app has the same ones. A
  // picture neither reads nor changes them.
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
  apps::ConfigSettingsParts::applyPending(settingsStore);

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
  // The files of the command line, opened unless a picture shows their order.
  if (!i_options.files.empty()) {
    logcatRuntime.dispatch(logcat::ToFiles{logcat::FilesChosen{
        ports::FileRefs::of(ports::VOLUME_ID_FILES, i_options.files)}});
    if (!i_options.order) {
      logcatRuntime.dispatch(logcat::ToFiles{logcat::FilesOpenPressed{}});
    }
  }

  // The link, the menu bar and the window.
  apps::LogcatLink logcatLink(logcatRuntime);
  const std::array<apps::FeatureLink*, 1U> links{&logcatLink};
  apps::MenuBarEffects barEffects(links, &devices, settingsStore);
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
  // A picture may show the Settings page or a page of a plugin. Any other
  // window starts on the Logcat page.
  const bool forLog = ticket.has_value() || !i_options.files.empty();
  const Page page =
      i_options.screenshot && !forLog ? i_options.page : PAGE_LOGCAT;
  desktop::DesktopConfigHost configHost(screen);
  apps::LogcatShell shell({.window = screen,
                           .plugins = plugins,
                           .bar = bar,
                           .logcat = logcatRuntime,
                           .links = links,
                           .title = i_options.title.value_or(std::string()),
                           .devices = true,
                           .configHost = configHost,
                           .settings = settingsStore},
                          *fonts, page, i_options.pluginPage);
  if (i_options.screenshot && i_options.colorTag) {
    shell.memory().filters.selected = 1U;  // so that its buttons show
  }
  if (i_options.filterDialog) {
    logcat::FilterDialog::openNew(shell.memory().filterDialog);
  }

  // What the log asked for in the last frame.
  logcat::AppViewResult after;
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
       .showLog = [&shell] { shell.showLog(); },
       .wake = screen.waker()});
  // The dialog and the browser that the plugins reach, and their saves.
  const apps::WindowSystemAccess systemAccess(
      plugins.host(), desktop::DesktopSystemCalls::make(screen));
  logcatEffects.setSources(logSources);
  // Files and folders dropped on the log.
  desktop::DesktopDrop drop(
      screen, pool,
      [&logcatRuntime](logcat::AppMsg i_msg) {
        logcatRuntime.dispatch(std::move(i_msg));
      },
      [&shell] { shell.memory().sideTab = logcat::SIDE_TAB_EXPLORER; });
  const std::function<void()> draw = [&] {
    after = shell.draw().logcat;
    drop.draw(after.dropZone, shell.look());
    logSources.poll();
  };

  int32_t code = EXIT_SUCCESS;
  if (i_options.screenshot) {
    const bool taken = desktop::WindowPicture::save(
        screen, bar, *i_options.screenshot, draw,
        [&] {
          return (page != PAGE_LOGCAT && page != PAGE_INTEGRATED) ||
                 LogcatPicture::setUp(screen, logcatRuntime, i_options, draw,
                                      std::chrono::steady_clock::now() +
                                          LOGCAT_PICTURE_PATIENCE);
        },
        "iv_logcat_desktop");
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
      if (after.animating) {
        wake();
      }
      if (after.redrawAfter) {
        const auto wanted =
            static_cast<uint32_t>(*after.redrawAfter * 1000.0) + 1U;
        redrawIn = std::min(redrawIn.value_or(wanted), wanted);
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
  iv::integrated::CrashReport::install("iv_logcat_desktop");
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
        "usage: iv_logcat_desktop [--adb PATH] [--fork TICKET] [--title TEXT]\n"
        "                         [--plugins FOLDER] [FILE...]\n"
        "       iv_logcat_desktop --screenshot OUT.png [dark|light|THEME]\n"
        "                         [--adb PATH]\n"
        "                         [--page logcat|settings|plugin:NAME/ID]\n"
        "                         [select] [bookmark] [filter] [order]\n"
        "                         [stream] [pause] [--quick TEXT]\n"
        "                         [--search TEXT] [--color-tag TEXT]\n"
        "                         [--hide-tag TEXT] [--from TIME] [--to TIME]\n"
        "                         [--lines N] [FILE...]\n",
        stderr);
  } catch (const std::exception& error) {
    // fputs cannot throw, which logging might.
    std::fputs("iv_logcat_desktop: ", stderr);
    std::fputs(error.what(), stderr);
    std::fputs("\n", stderr);
  } catch (...) {
    std::fputs("iv_logcat_desktop: unknown error\n", stderr);
  }
  return EXIT_FAILURE;
}
