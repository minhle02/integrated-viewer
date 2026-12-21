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

#include "BundledFonts.h"
#include "CaptureVolume.h"
#include "ClipboardHost.h"
#include "DesktopScreen.h"
#include "HandOver.h"
#include "IntegratedEffects.h"
#include "LogcatLink.h"
#include "PanelOverlay.h"
#include "PruneTask.h"
#include "ScrcpyLink.h"
#include "SettingsFolder.h"
#include "TerminalLink.h"
#include "iv/base/Error.h"
#include "iv/base/Log.h"
#include "iv/base/PathText.h"
#include "iv/bridge/LocalBridge.h"
#include "iv/device/AdbDeviceLink.h"
#include "iv/device/AdbDeviceService.h"
#include "iv/integrated/app/DeviceBarSource.h"
#include "iv/integrated/app/IntegratedUpdate.h"
#include "iv/integrated/ui/IntegratedView.h"
#include "iv/kvstorage/Store.h"
#include "iv/logcat/app/AppSettings.h"
#include "iv/logcat/app/AppUpdate.h"
#include "iv/logcat/app/EngineSource.h"
#include "iv/logcat/app/LogcatEffects.h"
#include "iv/logcat/app/StreamSource.h"
#include "iv/logcat/app/volumes/Volumes.h"
#include "iv/logcat/capture/CaptureService.h"
#include "iv/logcat/engine/EngineSettings.h"
#include "iv/logcat/ui/LogcatWidgetView.h"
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
#include "iv/platform/RoutedFileSystem.h"
#include "iv/platform/SocketTransport.h"
#include "iv/platform/ThreadPool.h"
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
// How much shell output may wait for the screen.
constexpr size_t FEED_LIMIT = size_t{4} * 1024U * 1024U;
// A little over the 0.5 s that the settings wait after a change.
constexpr uint32_t SETTINGS_WAIT_MS = 510U;
constexpr uint32_t WINDOW_WIDTH = 1600U;
constexpr uint32_t WINDOW_HEIGHT = 1000U;

struct Options {
  std::optional<std::filesystem::path> adb;
  std::optional<std::filesystem::path> screenshot;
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
    if ((word != "--adb" && word != "--screenshot") ||
        index + 1U >= i_arguments.size()) {
      return std::nullopt;
    }
    const std::filesystem::path path =
        base::PathText::fromUtf8(i_arguments[++index]);
    if (word == "--adb") {
      options.adb = path;
    } else {
      options.screenshot = path;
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
                   const mvu::Runtime<IntegratedUpdate>& i_runtime,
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

  // The settings of the user, for the quick commands of the terminal and the
  // recent values of the log's quick filter. A picture neither reads nor
  // changes them.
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
  scrcpy::MirrorEffects mirrorEffects(mirror, devices);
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
  scrcpy::PanelOverlay overlay(std::move(pluginFolders),
                               scrcpyRuntime.dispatcher());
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

  // The log, as apps/logcat-desktop has it, with no chooser of files and no
  // filter list. A picture leaves the captures alone.
  const auto disk = std::make_unique<platform::RoutedFileSystem>();
  const std::filesystem::path capturesFolder = beside("temp-live-run");
  platform::DiskTempFileStore captures(capturesFolder, "logcat");
  logcat::CaptureService streamer(devices, captures, screen.waker());
  disk->route(ports::VOLUME_ID_CAPTURES, captures);
  platform::DiskCacheStore caches;
  platform::ThreadPool pool(workerCount());
  pool.post(std::make_unique<apps::PruneTask>(captures));
  logcat::EngineSettings engineSettings;
  engineSettings.bufferCount = workerCount() + 1U;
  auto engine = bridge::LocalBridge::connect(
      logcat::Ports{*disk, pool, &streamer, &caches}, engineSettings,
      screen.waker());
  apps::ClipboardHost host(
      [&screen](const std::string& i_text) { screen.setClipboard(i_text); });
  logcat::Volumes volumes;
  volumes.add(apps::CaptureVolume::spec(capturesFolder, logcat::SAVE_KIND_NONE),
              apps::CaptureVolume::ops(captures, pool, screen.poster()));
  logcat::LogcatEffects logcatEffects(*engine, host, volumes, nullptr,
                                      &streamer, settingsStore);
  logcat::EngineSource engineSource(*engine);
  logcat::StreamSource streamSource(streamer);
  logcat::AppState start = logcat::AppSettings::read(settingsStore);
  // The widget does not show the filter list, so it must not hide lines, and
  // it never changes it, so it never writes it.
  start.filters.items.clear();
  start.filters.keepList = false;
  mvu::Runtime<logcat::AppUpdate> logcatRuntime(std::move(start), logcatEffects,
                                                {engineSource, streamSource},
                                                screen.waker());
  logcatRuntime.dispatch(logcat::AppStarted{volumes.specs()});
  logcat::LogcatWidgetMemory logcatMemory;

  // The links, the device bar and the window.
  apps::ScrcpyLink scrcpyLink(scrcpyRuntime);
  apps::TerminalLink terminalLink(terminalRuntime);
  apps::LogcatLink logcatLink(logcatRuntime);
  const std::array<apps::WidgetLink*, WIDGET_MAX> links{
      &scrcpyLink, &terminalLink, &logcatLink};
  apps::IntegratedEffects integratedEffects(links, devices);
  DeviceBarSource barSource(devices, screen.waker());
  mvu::Runtime<IntegratedUpdate> integrated(
      IntegratedState{}, integratedEffects, {barSource}, screen.waker());
  IntegratedViewMemory memory;
  ui::Look look;
  look.fonts = *fonts;

  logcat::LogcatWidgetResult after;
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
  const std::function<void()> draw = [&] {
    scrcpyRuntime.step();
    terminalRuntime.step();
    logcatRuntime.step();
    integrated.step();
    apps::HandOver::run(integrated.state(), links, integrated.dispatcher());
    look.mode =
        screen.systemPrefersDark() ? ui::THEME_MODE_DARK : ui::THEME_MODE_LIGHT;
    ui::Theme::apply(look.mode);
    IntegratedView::draw(integrated.state(), look, memory,
                         integrated.dispatcher(), widgets);
  };

  int32_t code = EXIT_SUCCESS;
  if (i_options.screenshot) {
    code = screenshot(screen, integrated, *i_options.screenshot, draw);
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
        "usage: iv_integrated_desktop [--adb PATH]\n"
        "       iv_integrated_desktop --screenshot OUT.png [--adb PATH]\n",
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
