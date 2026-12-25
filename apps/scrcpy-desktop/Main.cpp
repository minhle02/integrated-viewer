#include <charconv>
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
#include <system_error>
#include <thread>
#include <variant>
#include <vector>

#include "BundledFonts.h"
#include "DesktopScreen.h"
#include "PanelOverlay.h"
#include "SettingsFolder.h"
#include "iv/adb/Transport.h"
#include "iv/base/Error.h"
#include "iv/base/Log.h"
#include "iv/base/PathText.h"
#include "iv/device/AdbDeviceService.h"
#include "iv/kvstorage/Store.h"
#include "iv/mvu/Runtime.h"
#include "iv/platform/AdbLocator.h"
#include "iv/platform/CommandLine.h"
#include "iv/platform/DiskKvBackend.h"
#include "iv/platform/ExecutablePath.h"
#include "iv/platform/MappedFile.h"
#include "iv/platform/OpenH264Sink.h"
#include "iv/platform/PictureSlot.h"
#include "iv/platform/ProcessServerLauncher.h"
#include "iv/platform/ProgramLoop.h"
#include "iv/platform/SocketTransport.h"
#include "iv/plugin/host/PanelSettings.h"
#include "iv/scrcpy/app/ExecInbox.h"
#include "iv/scrcpy/app/MirrorEffects.h"
#include "iv/scrcpy/app/MirrorSource.h"
#include "iv/scrcpy/app/MirrorUpdate.h"
#include "iv/scrcpy/mirror/MirrorHub.h"
#include "iv/scrcpy/mirror/MirrorService.h"
#include "iv/scrcpy/ui/MirrorView.h"
#include "iv/ui/Fonts.h"
#include "iv/ui/Theme.h"
#include "iv/ui/Window.h"

namespace iv::scrcpy {
namespace {

using Runtime = mvu::Runtime<MirrorUpdate>;

// How long "adb start-server" may take.
constexpr std::chrono::seconds ADB_START_PATIENCE{15};
// How long a picture waits for the first picture of the mirror.
constexpr std::chrono::seconds PICTURE_PATIENCE{10};
// A changed setting is written 0.5 s after the last change; the frame after
// that writes it.
constexpr uint32_t SETTINGS_WAIT_MS = 510U;

struct Options {
  std::optional<std::filesystem::path> adb;
  std::optional<std::filesystem::path> screenshot;
  // How long to draw after the first picture, before the window is saved.
  std::chrono::seconds screenshotWait{0};
};

int32_t fail(const std::string_view i_message) {
  IV_LOG_ERROR("{}", i_message);
  std::println(stderr, "iv_scrcpy_desktop: {}", i_message);
  return EXIT_FAILURE;
}

std::optional<Options> parse(const std::vector<std::string>& i_arguments) {
  Options options;
  for (size_t index = 0U; index < i_arguments.size(); ++index) {
    const std::string_view word = i_arguments[index];
    if ((word != "--adb" && word != "--screenshot" &&
         word != "--screenshot-wait") ||
        index + 1U >= i_arguments.size()) {
      return std::nullopt;
    }
    if (word == "--screenshot-wait") {
      const std::string& text = i_arguments[++index];
      uint32_t seconds = 0U;
      const auto [end, error] =
          std::from_chars(text.data(), text.data() + text.size(), seconds);
      if (error != std::errc{} || end != text.data() + text.size()) {
        return std::nullopt;
      }
      options.screenshotWait = std::chrono::seconds(seconds);
      continue;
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

// Draws until i_done, or until the time is out. Whether it was done.
template <class Draw, class Done>
bool drawUntil(ui::Window& o_window, const Draw& i_draw, const Done& i_done,
               const std::chrono::seconds i_patience) {
  const auto wake = o_window.waker();
  const auto deadline = std::chrono::steady_clock::now() + i_patience;
  while (std::chrono::steady_clock::now() < deadline) {
    wake();  // a hidden window gets no input to wake it
    if (!o_window.frame(i_draw)) {
      return false;
    }
    if (i_done()) {
      return true;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  return false;
}

// Starts the mirror of the first ready device, waits for its first picture,
// and saves the window.
int32_t screenshot(ui::Window& o_window, Runtime& o_runtime,
                   const DesktopScreen& i_screen,
                   const std::filesystem::path& i_picture,
                   const std::chrono::seconds i_wait,
                   const std::function<void()>& i_draw) {
  const auto begun = std::chrono::steady_clock::now();
  const auto seconds = [&begun] {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() -
                                         begun)
        .count();
  };
  const auto firstReady = [&o_runtime]() -> std::optional<std::string> {
    for (const ports::Device& device : o_runtime.state().devices) {
      if (device.status == ports::DEVICE_STATUS_READY) {
        return device.serial;
      }
    }
    return std::nullopt;
  };
  std::optional<std::string> serial;
  const bool found = drawUntil(
      o_window, i_draw,
      [&] {
        serial = firstReady();
        return serial.has_value();
      },
      PICTURE_PATIENCE);
  if (!found || !serial) {
    return fail("no device is ready");
  }
  std::println(stderr, "device ready after {:.2f} s", seconds());
  o_runtime.dispatch(DeviceChosen{*serial});
  o_runtime.dispatch(StartPressed{});
  const bool shown = drawUntil(
      o_window, i_draw,
      [&] {
        return std::holds_alternative<MirrorRunning>(o_runtime.state().phase) &&
               i_screen.hasPicture();
      },
      PICTURE_PATIENCE);
  std::println(stderr, "first picture {} after {:.2f} s",
               shown ? "shown" : "NOT shown", seconds());
  if (!shown) {
    const auto* const stopped =
        std::get_if<MirrorStopped>(&o_runtime.state().phase);
    return fail(stopped != nullptr && stopped->error
                    ? stopped->error->message
                    : "the mirror gave no picture");
  }
  // A few more frames, so that the picture is on screen and not the first.
  // The wait lets the device change, such as turn, before the save.
  drawUntil(o_window, i_draw, [] { return false; }, i_wait);
  std::println(stderr, "saving after {:.2f} s, size {} x {}", seconds(),
               o_runtime.state().videoWidth, o_runtime.state().videoHeight);
  const auto saved = o_window.saveFrame(i_draw, i_picture);
  o_runtime.dispatch(StopPressed{});
  o_runtime.step();
  return saved ? EXIT_SUCCESS : fail(saved.error().message);
}

int32_t run(const Options& i_options) {
  // Declared before the window, which reads from them for as long as it lives.
  const auto fontFiles = apps::BundledFonts::open();
  if (!fontFiles) {
    return fail(fontFiles.error().message);
  }
  ui::WindowSettings settings;
  settings.title = "Scrcpy";
  settings.width = 1100U;
  settings.height = 800U;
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

  // Before everything that uses them, as long as it lives.
  platform::SocketTransport transport(platform::AdbLocator::serverPort());
  platform::ProcessServerLauncher launcher(
      platform::AdbLocator::find(i_options.adb,
                                 platform::AdbLocator::environment()),
      ADB_START_PATIENCE);
  // The loop of the device features. It runs once they are made, and stops
  // before they end.
  auto loop = platform::ProgramLoop::make();
  if (!loop) {
    return fail(loop.error().message);
  }
  device::AdbDeviceService devices((*loop)->router(), transport, launcher,
                                   device::AdbTimes{});
  MirrorHub hub((*loop)->router(), readServer());

  // The decoder runs on the loop's CPU pool: it is made before the loop
  // starts, and ends after it stops.
  platform::PictureSlot slot;
  auto sink = platform::OpenH264Sink::load(beside(IV_OPENH264_FILE), slot,
                                           screen.waker());
  if (!sink) {
    IV_LOG_ERROR("{}", sink.error().message);
    std::println(stderr, "iv_scrcpy_desktop: no video decoder: {}",
                 sink.error().message);
  }
  MirrorService mirror(hub, sink ? sink->get() : nullptr, screen.waker());
  const platform::ProgramLoop::Running running = (*loop)->start();
  ExecInbox execInbox;
  MirrorEffects effects(mirror, devices, execInbox);
  MirrorSource source(mirror, devices, screen.waker());
  // The settings of the user: the choice of the plugins' panel, and whether
  // it is open. A picture neither reads nor changes them.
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
  Runtime runtime(
      PanelOverlay::startState(settingsStore, plugin::PanelSettings::SECTION),
      effects, {source}, screen.waker());

  DesktopScreen picture(slot, screen);
  // The plugins beside the program, then those of the user: a later one
  // replaces an earlier one with the same id.
  std::vector<std::filesystem::path> pluginFolders{beside("plugins")};
  if (const auto userFolder = apps::SettingsFolder::root()) {
    pluginFolders.push_back(*userFolder / "plugins");
  }
  PanelOverlay overlay(std::move(pluginFolders), runtime.dispatcher(),
                       execInbox, settingsStore, plugin::PanelSettings::SECTION,
                       [&screen](const uint32_t i_milliseconds) {
                         screen.redrawWithin(i_milliseconds);
                       });
  MirrorView view(picture, &overlay);
  ui::Look look;
  look.fonts = *fonts;
  const std::function<void()> draw = [&] {
    runtime.step();
    look.theme = ui::Theme::forSystem(screen.systemPrefersDark());
    ui::Theme::apply(look.theme);
    view.draw(runtime.state(), look, runtime.dispatcher());
  };

  if (i_options.screenshot) {
    return screenshot(screen, runtime, picture, *i_options.screenshot,
                      i_options.screenshotWait, draw);
  }
  while (screen.frame(draw)) {
    if (settingsStore != nullptr) {
      settingsStore->tick(std::chrono::steady_clock::now());
      if (settingsStore->hasPending()) {
        screen.redrawWithin(SETTINGS_WAIT_MS);
      }
    }
  }
  if (settingsStore != nullptr) {
    settingsStore->flush();
  }
  return EXIT_SUCCESS;
}

}  // namespace
}  // namespace iv::scrcpy

// `int` appears only because the language requires it for main().
int main(const int argc, const char* const argv[]) {
  try {
    const std::vector<std::string> arguments =
        iv::platform::CommandLine::arguments({argv, argv + argc});
    const auto options = iv::scrcpy::parse(arguments);
    if (options) {
      return iv::scrcpy::run(*options);
    }
    std::fputs(
        "usage: iv_scrcpy_desktop [--adb PATH]\n"
        "       iv_scrcpy_desktop --screenshot OUT.png [--screenshot-wait "
        "SECONDS] [--adb PATH]\n",
        stderr);
  } catch (const std::exception& error) {
    // fputs cannot throw, which logging might.
    std::fputs("iv_scrcpy_desktop: ", stderr);
    std::fputs(error.what(), stderr);
    std::fputs("\n", stderr);
  } catch (...) {
    std::fputs("iv_scrcpy_desktop: unknown error\n", stderr);
  }
  return EXIT_FAILURE;
}
