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

#include "AutoStart.h"
#include "BundledFonts.h"
#include "DesktopHost.h"
#include "DesktopScreen.h"
#include "DesktopVolumes.h"
#include "DeviceBarEffects.h"
#include "ForkStart.h"
#include "HandOver.h"
#include "LogcatLink.h"
#include "PanelOverlay.h"
#include "PruneTask.h"
#include "ScrcpyLink.h"
#include "SettingsFolder.h"
#include "TerminalLink.h"
#include "ThemeSettings.h"
#include "iv/base/Error.h"
#include "iv/base/Log.h"
#include "iv/base/PathText.h"
#include "iv/bridge/LocalBridge.h"
#include "iv/device/AdbDeviceLink.h"
#include "iv/device/AdbDeviceService.h"
#include "iv/devicebar/app/DeviceBarSource.h"
#include "iv/devicebar/app/DeviceBarUpdate.h"
#include "iv/devicebar/ui/ChangeDeviceDialog.h"
#include "iv/devicebar/ui/DeviceBarView.h"
#include "iv/integrated/app/IntegratedUpdate.h"
#include "iv/integrated/ui/IntegratedView.h"
#include "iv/integrated/ui/ShellView.h"
#include "iv/kvstorage/Store.h"
#include "iv/logcat/app/AppSettings.h"
#include "iv/logcat/app/AppUpdate.h"
#include "iv/logcat/app/EngineSource.h"
#include "iv/logcat/app/LogcatEffects.h"
#include "iv/logcat/app/StreamSource.h"
#include "iv/logcat/app/volumes/Volumes.h"
#include "iv/logcat/capture/CaptureService.h"
#include "iv/logcat/engine/EngineSettings.h"
#include "iv/logcat/ui/AppView.h"
#include "iv/logcat/ui/LogcatWidgetView.h"
#include "iv/mvu/NoEffects.h"
#include "iv/mvu/Runtime.h"
#include "iv/platform/AdbLocator.h"
#include "iv/platform/CommandLine.h"
#include "iv/platform/DiskCacheStore.h"
#include "iv/platform/DiskKvBackend.h"
#include "iv/platform/DiskTempFileStore.h"
#include "iv/platform/ExecutablePath.h"
#include "iv/platform/MappedFile.h"
#include "iv/platform/OpenH264Sink.h"
#include "iv/platform/PictureSlot.h"
#include "iv/platform/ProcessServerLauncher.h"
#include "iv/platform/ProcessStarter.h"
#include "iv/platform/RoutedFileSystem.h"
#include "iv/platform/SocketTransport.h"
#include "iv/platform/StdFileSystem.h"
#include "iv/platform/ThreadPool.h"
#include "iv/scrcpy/app/ExecInbox.h"
#include "iv/scrcpy/app/MirrorEffects.h"
#include "iv/scrcpy/app/MirrorSource.h"
#include "iv/scrcpy/app/MirrorUpdate.h"
#include "iv/scrcpy/mirror/MirrorService.h"
#include "iv/scrcpy/ui/ScrcpyWidgetView.h"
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

// How long "adb start-server" may take.
constexpr std::chrono::seconds ADB_START_PATIENCE{15};
// How long a picture of the window waits for the devices to be known.
constexpr std::chrono::seconds SCREENSHOT_PATIENCE{5};
// What a change of device asks while a widget is active.
constexpr const char* CHANGE_QUESTION =
    "Changing device will stop the scrcpy, shell, and logcat. Are you sure?";
// How long the scrcpy widget and the terminal widget wait for a device, at the
// start and after the device went away, before they start by themselves.
constexpr std::chrono::seconds AUTO_START_PATIENCE{30};
// How much shell output may wait for the screen.
constexpr size_t FEED_LIMIT = size_t{4} * 1024U * 1024U;
// A little over the 0.5 s that the settings wait after a change.
constexpr uint32_t SETTINGS_WAIT_MS = 510U;
constexpr uint32_t WINDOW_WIDTH = 1600U;
constexpr uint32_t WINDOW_HEIGHT = 1000U;

struct Options {
  std::optional<std::filesystem::path> adb;
  std::optional<std::filesystem::path> screenshot;
  // The ticket of another window, which this one goes on from.
  std::optional<std::string> fork;
  // The page that a picture shows.
  Page page = PAGE_INTEGRATED;
  // The theme that a picture shows. Empty: the theme of the system.
  std::optional<ui::ThemeId> theme;
};

int32_t fail(const std::string_view i_message) {
  IV_LOG_ERROR("{}", i_message);
  std::println(stderr, "iv_integrated_desktop: {}", i_message);
  return EXIT_FAILURE;
}

std::optional<Options> parse(const std::vector<std::string>& i_arguments) {
  Options options;
  for (size_t index = 0U; index < i_arguments.size(); ++index) {
    const std::string_view word = i_arguments[index];
    if ((word != "--adb" && word != "--screenshot" && word != "--fork" &&
         word != "--page") ||
        index + 1U >= i_arguments.size()) {
      return std::nullopt;
    }
    const std::string& value = i_arguments[++index];
    if (word == "--adb") {
      options.adb = base::PathText::fromUtf8(value);
    } else if (word == "--screenshot") {
      options.screenshot = base::PathText::fromUtf8(value);
      // A theme word may come after the file name.
      if (index + 1U < i_arguments.size() &&
          !i_arguments[index + 1U].starts_with("--")) {
        const std::string_view name = i_arguments[++index];
        if (name == "dark" || name == "light") {
          options.theme = ui::Theme::forSystem(name == "dark");
        } else {
          options.theme = ui::Theme::find(name);
          if (!options.theme) {
            return std::nullopt;
          }
        }
      }
    } else if (word == "--fork") {
      options.fork = value;
    } else if (value == "logcat") {
      options.page = PAGE_LOGCAT;
    } else if (value != "integrated") {
      return std::nullopt;
    }
  }
  return options;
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

// Draws the idle window, once the devices are known or the time is out, and
// saves it.
int32_t screenshot(ui::Window& o_window,
                   const mvu::Runtime<devicebar::DeviceBarUpdate>& i_runtime,
                   const std::filesystem::path& i_picture,
                   const std::function<void()>& i_draw) {
  const auto wake = o_window.waker();
  const auto deadline = std::chrono::steady_clock::now() + SCREENSHOT_PATIENCE;
  uint32_t settled = 0U;
  while (settled < 5U && std::chrono::steady_clock::now() < deadline) {
    wake();  // a hidden window gets no input to wake it
    if (!o_window.frame(i_draw)) {
      return fail("the window was closed");
    }
    const bool known = !i_runtime.state().devices.empty() ||
                       i_runtime.state().devicesError.has_value();
    settled = known ? settled + 1U : 0U;
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  // The window as it is, with or without devices.
  const auto saved = o_window.saveFrame(i_draw, i_picture);
  return saved ? EXIT_SUCCESS : fail(saved.error().message);
}

int32_t run(const Options& i_options) {
  // Declared before the window, which reads from them for as long as it lives.
  const auto fontFiles = apps::BundledFonts::open();
  if (!fontFiles) {
    return fail(fontFiles.error().message);
  }
  ui::WindowSettings settings;
  settings.title = "Integrated Viewer";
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
  // as it lives: the transport, the launcher, the devices and the link.
  platform::SocketTransport transport(platform::AdbLocator::serverPort());
  platform::ProcessServerLauncher launcher(
      platform::AdbLocator::find(i_options.adb,
                                 platform::AdbLocator::environment()),
      ADB_START_PATIENCE);
  device::AdbDeviceService devices(transport, launcher, device::AdbTimes{});
  device::AdbDeviceLink link(transport, launcher, device::AdbTimes{});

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

  // Scrcpy, as apps/scrcpy-desktop has it.
  platform::PictureSlot slot;
  auto sink = platform::OpenH264Sink::load(beside(IV_OPENH264_FILE), slot,
                                           screen.waker());
  if (!sink) {
    IV_LOG_ERROR("{}", sink.error().message);
    std::println(stderr, "iv_integrated_desktop: no video decoder: {}",
                 sink.error().message);
  }
  scrcpy::MirrorService mirror(link, sink ? sink->get() : nullptr, readServer(),
                               screen.waker());
  scrcpy::ExecInbox execInbox;
  scrcpy::MirrorEffects mirrorEffects(mirror, devices, execInbox);
  scrcpy::MirrorSource mirrorSource(mirror, devices, screen.waker());
  mvu::Runtime<scrcpy::MirrorUpdate> scrcpyRuntime(
      scrcpy::MirrorState{}, mirrorEffects, {mirrorSource}, screen.waker());
  scrcpy::DesktopScreen picture(slot, screen);
  // The plugins beside the program, then those of the user: a later one
  // replaces an earlier one with the same id.
  std::vector<std::filesystem::path> pluginFolders{beside("plugins")};
  if (const auto userFolder = apps::SettingsFolder::root()) {
    pluginFolders.push_back(*userFolder / "plugins");
  }
  scrcpy::PanelOverlay overlay(
      std::move(pluginFolders), scrcpyRuntime.dispatcher(), execInbox,
      settingsStore, [&screen](const uint32_t i_milliseconds) {
        screen.redrawWithin(i_milliseconds);
      });
  scrcpy::ScrcpyWidgetView scrcpyView(picture, &overlay);

  // The terminal, as apps/terminal-desktop has it.
  terminal::Feed feed(FEED_LIMIT);
  terminal::ShellService shell(link, feed, screen.waker());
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

  // The log, as apps/logcat-desktop has it: the files of the disk, and the
  // captures of streams.
  platform::StdFileSystem diskFiles;
  const auto disk = std::make_unique<platform::RoutedFileSystem>();
  const std::filesystem::path capturesFolder = beside("temp-live-run");
  platform::DiskTempFileStore captures(capturesFolder, "logcat");
  logcat::CaptureService streamer(devices, captures, screen.waker());
  disk->route(ports::VOLUME_ID_FILES, diskFiles);
  disk->route(ports::VOLUME_ID_CAPTURES, captures);
  platform::DiskCacheStore caches;
  platform::ThreadPool pool(workerCount());
  pool.post(std::make_unique<apps::PruneTask>(captures));
  logcat::EngineSettings engineSettings;
  engineSettings.bufferCount = workerCount() + 1U;
  auto engine = bridge::LocalBridge::connect(
      logcat::Ports{*disk, pool, &streamer, &caches}, engineSettings,
      screen.waker());
  // A new window is a new process of this program, with the same adb.
  platform::ProcessStarter starter;
  desktop::DesktopHost host(screen, [&](const std::string& i_ticket) {
    const auto program = platform::ExecutablePath::file();
    if (!program) {
      IV_LOG_ERROR("cannot open a window: the program is not known");
      return false;
    }
    std::vector<std::string> words;
    if (i_options.adb) {
      words = {"--adb", base::PathText::utf8(*i_options.adb)};
    }
    words.insert(words.end(), {"--fork", i_ticket});
    return starter.start(*program, words).has_value();
  });
  logcat::Volumes volumes;
  desktop::DesktopVolumes::addTo(volumes, pool, screen.poster(), &captures,
                                 capturesFolder);
  logcat::LogcatEffects logcatEffects(*engine, host, volumes, &host, &streamer,
                                      settingsStore);
  logcat::EngineSource engineSource(*engine);
  logcat::StreamSource streamSource(streamer);
  mvu::Runtime<logcat::AppUpdate> logcatRuntime(
      logcat::AppSettings::read(settingsStore), logcatEffects,
      {engineSource, streamSource}, screen.waker());
  logcatRuntime.dispatch(logcat::AppStarted{volumes.specs()});
  // A fork goes on from the log of the window that opened it.
  const auto ticket =
      i_options.fork ? apps::ForkStart::read(*i_options.fork) : std::nullopt;
  if (ticket) {
    apps::ForkStart::check(*ticket, captures, pool, screen.poster(),
                           logcatRuntime.dispatcher());
  }
  logcat::LogcatWidgetMemory logcatMemory;
  // The Logcat page: the device bar chooses its device and the theme.
  logcat::AppViewMemory pageMemory;
  pageMemory.offers = {.devices = true, .newWindow = true};

  // The links, the device bar and the window.
  apps::ScrcpyLink scrcpyLink(scrcpyRuntime);
  apps::TerminalLink terminalLink(terminalRuntime);
  apps::LogcatLink logcatLink(logcatRuntime);
  const std::array<apps::FeatureLink*, WIDGET_MAX> links{
      &scrcpyLink, &terminalLink, &logcatLink};
  apps::DeviceBarEffects barEffects(links, &devices, settingsStore);
  // A picture shows the idle window, and a fork window is for the log.
  apps::AutoStart autoStart(
      devicebar::LinkSet().set(WIDGET_SCRCPY).set(WIDGET_TERMINAL),
      !i_options.screenshot && !ticket, apps::AutoStart::Clock::now(),
      AUTO_START_PATIENCE);
  devicebar::DeviceBarSource barSource(devices, screen.waker());
  devicebar::DeviceBarState barStart = apps::ForkStart::bar(ticket);
  // The theme picked before, or the one of the picture. Empty: the system's.
  if (const auto theme = i_options.screenshot
                             ? i_options.theme
                             : apps::ThemeSettings::read(settingsStore)) {
    barStart.theme = std::string(ui::Theme::palette(*theme).name);
  }
  mvu::Runtime<devicebar::DeviceBarUpdate> bar(std::move(barStart), barEffects,
                                               {barSource}, screen.waker());
  // A fork window is for the log.
  IntegratedState shellStart;
  if (ticket) {
    shellStart.page = PAGE_LOGCAT;
  } else if (i_options.screenshot) {
    shellStart.page = i_options.page;
  }
  mvu::NoEffects<IntegratedMsg> shellEffects;
  mvu::Runtime<IntegratedUpdate> integrated(shellStart, shellEffects, {},
                                            screen.waker());
  IntegratedViewMemory memory;
  ui::Look look;
  look.fonts = *fonts;

  // What the log asked for in the last frame, from the page that drew it.
  logcat::LogcatWidgetResult after;
  logcat::AppViewResult pageAfter;
  const Widgets widgets{.scrcpy =
                            [&] {
                              scrcpyView.draw(scrcpyRuntime.state(), look,
                                              scrcpyRuntime.dispatcher());
                            },
                        .terminal =
                            [&] {
                              terminalView.draw(terminalRuntime.state(), look,
                                                terminalRuntime.dispatcher());
                            },
                        .logcat =
                            [&] {
                              after = logcat::LogcatWidgetView::draw(
                                  logcatRuntime.state(), look, logcatMemory,
                                  logcatRuntime.dispatcher());
                            }};
  const Pages pages{
      .bar =
          [&] {
            devicebar::DeviceBarView::draw({bar.state()}, look,
                                           bar.dispatcher());
          },
      .integrated = [&] { IntegratedView::draw(look, memory, widgets); },
      .logcat =
          [&] {
            pageAfter =
                logcat::AppView::fill(logcatRuntime.state(), look, pageMemory,
                                      logcatRuntime.dispatcher());
          }};
  const std::function<void()> draw = [&] {
    scrcpyRuntime.step();
    terminalRuntime.step();
    logcatRuntime.step();
    bar.step();
    integrated.step();
    apps::HandOver::run(bar.state(), links, bar.dispatcher());
    autoStart.run(bar.state(), links, bar.dispatcher(),
                  apps::AutoStart::Clock::now());
    look.theme = devicebar::DeviceBarView::themeOf(bar.state().theme,
                                                   screen.systemPrefersDark());
    ui::Theme::apply(look.theme);
    after = {};
    pageAfter = {};
    ShellView::draw(integrated.state(), look, integrated.dispatcher(), pages);
    devicebar::ChangeDeviceDialog::draw(bar.state(), CHANGE_QUESTION, look,
                                        bar.dispatcher());
    if (after.filtersPressed) {
      pageMemory.sideTab = logcat::SIDE_TAB_FILTERS;
    }
    if (after.fullViewPressed || after.filtersPressed) {
      integrated.dispatch(PagePicked{PAGE_LOGCAT});
    }
  };

  int32_t code = EXIT_SUCCESS;
  if (i_options.screenshot) {
    code = screenshot(screen, bar, *i_options.screenshot, draw);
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
  if (settingsStore != nullptr) {
    settingsStore->flush();
  }
  engine.reset();  // the runtime, effects and source are done with it by now
  pool.shutdown();
  return code;
}

}  // namespace
}  // namespace iv::integrated

// `int` appears only because the language requires it for main().
int main(const int argc, const char* const argv[]) {
  try {
    const std::vector<std::string> arguments =
        iv::platform::CommandLine::arguments({argv, argv + argc});
    const auto options = iv::integrated::parse(arguments);
    if (options) {
      return iv::integrated::run(*options);
    }
    std::fputs(
        "usage: iv_integrated_desktop [--adb PATH] [--fork TICKET]\n"
        "       iv_integrated_desktop --screenshot OUT.png [dark|light|THEME]\n"
        "                             [--adb PATH]\n"
        "                             [--page integrated|logcat]\n",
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
