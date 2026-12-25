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
#include "SettingsFolder.h"
#include "iv/base/Error.h"
#include "iv/base/Log.h"
#include "iv/base/PathText.h"
#include "iv/device/AdbDeviceLink.h"
#include "iv/device/AdbDeviceService.h"
#include "iv/kvstorage/Store.h"
#include "iv/mvu/Runtime.h"
#include "iv/platform/AdbLocator.h"
#include "iv/platform/CommandLine.h"
#include "iv/platform/DiskKvBackend.h"
#include "iv/platform/ProcessServerLauncher.h"
#include "iv/platform/ProgramLoop.h"
#include "iv/platform/SocketTransport.h"
#include "iv/terminal/app/QuickSettings.h"
#include "iv/terminal/app/TerminalEffects.h"
#include "iv/terminal/app/TerminalSource.h"
#include "iv/terminal/app/TerminalUpdate.h"
#include "iv/terminal/core/Feed.h"
#include "iv/terminal/session/ShellService.h"
#include "iv/terminal/ui/TerminalView.h"
#include "iv/ui/Fonts.h"
#include "iv/ui/Theme.h"
#include "iv/ui/Window.h"

namespace iv::terminal {
namespace {

using Runtime = mvu::Runtime<TerminalUpdate>;

// How long "adb start-server" may take.
constexpr std::chrono::seconds ADB_START_PATIENCE{15};
// How long a step of a screenshot may take.
constexpr std::chrono::seconds STEP_PATIENCE{10};
// How much output may wait for the screen.
constexpr size_t FEED_LIMIT = size_t{4} * 1024U * 1024U;
// A frame this long after a change of the settings writes them.
constexpr uint32_t SETTINGS_WAIT_MS = 600U;

struct Options {
  std::optional<std::filesystem::path> adb;
  std::optional<std::filesystem::path> screenshot;
  // How long to draw after the shell runs, before the window is saved.
  std::chrono::seconds screenshotWait{1};
  // A line to type once the shell runs.
  std::string screenshotType;
  // Save the window before a shell is started.
  bool screenshotIdle = false;
};

int32_t fail(const std::string_view i_message) {
  IV_LOG_ERROR("{}", i_message);
  std::println(stderr, "iv_terminal_desktop: {}", i_message);
  return EXIT_FAILURE;
}

std::optional<Options> parse(const std::vector<std::string>& i_arguments) {
  Options options;
  for (size_t index = 0U; index < i_arguments.size(); ++index) {
    const std::string_view word = i_arguments[index];
    if (word == "--screenshot-idle") {
      options.screenshotIdle = true;
      continue;
    }
    if ((word != "--adb" && word != "--screenshot" &&
         word != "--screenshot-wait" && word != "--screenshot-type") ||
        index + 1U >= i_arguments.size()) {
      return std::nullopt;
    }
    const std::string& value = i_arguments[++index];
    if (word == "--screenshot-wait") {
      uint32_t seconds = 0U;
      const auto [end, error] =
          std::from_chars(value.data(), value.data() + value.size(), seconds);
      if (error != std::errc{} || end != value.data() + value.size()) {
        return std::nullopt;
      }
      options.screenshotWait = std::chrono::seconds(seconds);
    } else if (word == "--screenshot-type") {
      options.screenshotType = value;
    } else if (word == "--adb") {
      options.adb = base::PathText::fromUtf8(value);
    } else {
      options.screenshot = base::PathText::fromUtf8(value);
    }
  }
  return options;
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

// Chooses the first ready device, starts its shell unless idle is asked for,
// types a line if one is given, and saves the window.
int32_t screenshot(ui::Window& o_window, Runtime& o_runtime,
                   const Options& i_options,
                   const std::filesystem::path& i_picture,
                   const std::function<void()>& i_draw) {
  std::optional<std::string> serial;
  const bool found = drawUntil(
      o_window, i_draw,
      [&] {
        for (const ports::Device& device : o_runtime.state().devices) {
          if (device.status == ports::DEVICE_STATUS_READY) {
            serial = device.serial;
            return true;
          }
        }
        return false;
      },
      STEP_PATIENCE);
  if (!found || !serial) {
    return fail("no device is ready");
  }
  o_runtime.dispatch(DeviceChosen{*serial});
  if (!i_options.screenshotIdle) {
    o_runtime.dispatch(StartPressed{});
    const bool running = drawUntil(
        o_window, i_draw,
        [&] {
          return std::holds_alternative<ShellRunning>(o_runtime.state().phase);
        },
        STEP_PATIENCE);
    if (!running) {
      return fail("the shell did not start");
    }
    if (!i_options.screenshotType.empty()) {
      o_runtime.dispatch(Typed{i_options.screenshotType + "\r"});
    }
  }
  drawUntil(o_window, i_draw, [] { return false; }, i_options.screenshotWait);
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
  settings.title = "Terminal";
  settings.width = 1100U;
  settings.height = 760U;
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

  // The quick commands. Without a folder for them, they are not kept.
  std::optional<platform::DiskKvBackend> backend;
  std::optional<kvstorage::Store> store;
  if (const auto folder = apps::SettingsFolder::of("default")) {
    backend.emplace(*folder);
    store.emplace(kvstorage::Store::open(*backend));
  } else {
    IV_LOG_ERROR("no folder for settings: {}", folder.error().message);
  }
  kvstorage::Store* const settingsStore = store ? &*store : nullptr;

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
  const platform::ProgramLoop::Running running = (*loop)->start();
  device::AdbDeviceLink link(transport, launcher, device::AdbTimes{});

  Feed feed(FEED_LIMIT);
  ShellService shell(link, feed, screen.waker());
  TerminalEffects effects(shell, devices, feed, settingsStore);
  TerminalSource source(shell, devices, screen.waker());
  Runtime runtime(QuickSettings::read(settingsStore), effects, {source},
                  screen.waker());

  ScreenView view(feed, {.setClipboard =
                             [&screen](const std::string& i_text) {
                               screen.setClipboard(i_text);
                             },
                         .redrawWithin =
                             [&screen](const uint32_t i_milliseconds) {
                               screen.redrawWithin(i_milliseconds);
                             },
                         .wake = screen.waker(),
                         .menuPaste = true});
  TerminalView terminal(view);
  ui::Look look;
  look.fonts = *fonts;
  const std::function<void()> draw = [&] {
    runtime.step();
    look.theme = ui::Theme::forSystem(screen.systemPrefersDark());
    ui::Theme::apply(look.theme);
    terminal.draw(runtime.state(), look, runtime.dispatcher());
  };

  int32_t code = EXIT_SUCCESS;
  if (i_options.screenshot) {
    code = screenshot(screen, runtime, i_options, *i_options.screenshot, draw);
  } else {
    while (screen.frame(draw)) {
      if (settingsStore != nullptr) {
        settingsStore->tick(std::chrono::steady_clock::now());
        if (settingsStore->hasPending()) {
          // A frame after the 0.5 s has the tick that writes it.
          screen.redrawWithin(SETTINGS_WAIT_MS);
        }
      }
    }
  }
  if (settingsStore != nullptr) {
    settingsStore->flush();
  }
  return code;
}

}  // namespace
}  // namespace iv::terminal

// `int` appears only because the language requires it for main().
int main(const int argc, const char* const argv[]) {
  try {
    const std::vector<std::string> arguments =
        iv::platform::CommandLine::arguments({argv, argv + argc});
    const auto options = iv::terminal::parse(arguments);
    if (options) {
      return iv::terminal::run(*options);
    }
    std::fputs(
        "usage: iv_terminal_desktop [--adb PATH]\n"
        "       iv_terminal_desktop --screenshot OUT.png [--screenshot-idle]\n"
        "           [--screenshot-type LINE] [--screenshot-wait SECONDS] "
        "[--adb PATH]\n",
        stderr);
  } catch (const std::exception& error) {
    // fputs cannot throw, which logging might.
    std::fputs("iv_terminal_desktop: ", stderr);
    std::fputs(error.what(), stderr);
    std::fputs("\n", stderr);
  } catch (...) {
    std::fputs("iv_terminal_desktop: unknown error\n", stderr);
  }
  return EXIT_FAILURE;
}
