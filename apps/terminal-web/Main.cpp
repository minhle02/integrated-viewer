#include <emscripten/emscripten.h>
#include <emscripten/html5.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <expected>
#include <functional>
#include <memory>
#include <string>

#include "BundledFonts.h"
#include "iv/base/Error.h"
#include "iv/device/AdbDeviceLink.h"
#include "iv/device/AdbDeviceService.h"
#include "iv/kvstorage/Store.h"
#include "iv/mvu/Runtime.h"
#include "iv/platform/BrowserKvBackend.h"
#include "iv/platform/BrowserTransport.h"
#include "iv/platform/ProgramLoop.h"
#include "iv/ports/DeviceService.h"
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

// How much output may wait for the screen.
constexpr size_t FEED_LIMIT = size_t{4} * 1024U * 1024U;
// A frame this long after a change of the settings writes them.
constexpr uint32_t SETTINGS_WAIT_MS = 600U;

// fputs is used because it cannot throw. The page shows what is printed.
void report(const char* const i_message) {
  std::fputs("iv_terminal_web: ", stderr);
  std::fputs(i_message, stderr);
  std::fputs("\n", stderr);
}

// The devices of a page that has no window.ivAdbHost: there are none, and the
// view says why.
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
  std::expected<std::unique_ptr<ports::LiveSource>, base::Error> openLogcat(
      const std::string& /*i_serial*/) override {
    return std::unexpected(
        base::Error{base::ERROR_CODE_IO, "this page has no devices"});
  }
};

using Runtime = mvu::Runtime<TerminalUpdate>;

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
    ui::WindowSettings settings;
    settings.title = "Terminal";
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
    return std::unique_ptr<WebApp>(
        new WebApp(std::move(*fontFiles), std::move(*window), *fonts));
  }

  void tick() {
    const auto draw = [this] {
      m_runtime.step();
      m_look.theme = ui::Theme::forSystem(m_window->systemPrefersDark());
      ui::Theme::apply(m_look.theme);
      m_view.draw(m_runtime.state(), m_look, m_runtime.dispatcher());
    };
    m_window->frame(draw);  // never false: a page is not closed from within
    m_store.tick(std::chrono::steady_clock::now());
    if (m_store.hasPending()) {
      m_window->redrawWithin(SETTINGS_WAIT_MS);
    }
  }

  void flushSettings() { m_store.flush(); }

 private:
  WebApp(apps::FontFiles i_fontFiles, std::unique_ptr<ui::Window> i_window,
         const ui::FontSet i_fonts)
      : m_fontFiles(std::move(i_fontFiles)),
        m_window(std::move(i_window)),
        m_transport(platform::BrowserTimes{}),
        m_loop(platform::ProgramLoop::make().value()),
        m_devices(makeDevices()),
        m_running(m_loop->start()),
        m_link(m_transport, device::AdbTimes{}),
        m_feed(FEED_LIMIT),
        m_shell(m_link, m_feed, m_window->waker()),
        m_backend("iv:default:"),
        m_store(kvstorage::Store::open(m_backend)),
        m_effects(m_shell, *m_devices, m_feed, &m_store),
        m_source(m_shell, *m_devices, m_window->waker()),
        m_runtime(QuickSettings::read(&m_store), m_effects, {m_source},
                  m_window->waker()),
        m_screen(m_feed,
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
        m_view(m_screen) {
    m_look.fonts = i_fonts;
    // The settings are written when the page is hidden or closed: there may be
    // no later frame.
    emscripten_set_visibilitychange_callback(this, false, onVisibility);
    emscripten_set_beforeunload_callback(this, onBeforeUnload);
  }

  std::unique_ptr<ports::DeviceService> makeDevices() {
    if (platform::BrowserTransport::isOffered()) {
      return std::make_unique<device::AdbDeviceService>(
          m_loop->router(), m_transport, device::AdbTimes{});
    }
    return std::make_unique<NoDevices>();
  }

  apps::FontFiles m_fontFiles;  // Dear ImGui reads them as long as it lives
  std::unique_ptr<ui::Window> m_window;
  platform::BrowserTransport m_transport;
  // The loop of the device features, on this thread. It runs once they are
  // made, and stops before they end.
  std::unique_ptr<platform::ProgramLoop> m_loop;
  std::unique_ptr<ports::DeviceService> m_devices;
  platform::ProgramLoop::Running m_running;
  device::AdbDeviceLink m_link;
  Feed m_feed;
  ShellService m_shell;
  platform::BrowserKvBackend m_backend;
  kvstorage::Store m_store;
  TerminalEffects m_effects;
  TerminalSource m_source;
  Runtime m_runtime;
  ScreenView m_screen;
  TerminalView m_view;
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
}  // namespace iv::terminal

// `int` appears only because the language requires it for main().
int main() {
  // Nothing may escape main().
  try {
    return iv::terminal::run();
  } catch (const std::exception& error) {
    iv::terminal::report(error.what());
  } catch (...) {
    iv::terminal::report("unknown error");
  }
  return EXIT_FAILURE;
}
