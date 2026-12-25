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
#include <vector>

#include "BrowserOverlayPainter.h"
#include "BundledFonts.h"
#include "FetchAssetSource.h"
#include "PanelOverlay.h"
#include "WebScreen.h"
#include "iv/base/Error.h"
#include "iv/base/Log.h"
#include "iv/device/AdbDeviceLink.h"
#include "iv/device/AdbDeviceService.h"
#include "iv/kvstorage/Store.h"
#include "iv/mvu/Runtime.h"
#include "iv/platform/BrowserKvBackend.h"
#include "iv/platform/BrowserTransport.h"
#include "iv/platform/BrowserVideo.h"
#include "iv/platform/MappedFile.h"
#include "iv/platform/ProgramLoop.h"
#include "iv/plugin/host/PanelSettings.h"
#include "iv/ports/DeviceService.h"
#include "iv/scrcpy/app/ExecInbox.h"
#include "iv/scrcpy/app/MirrorEffects.h"
#include "iv/scrcpy/app/MirrorSource.h"
#include "iv/scrcpy/app/MirrorUpdate.h"
#include "iv/scrcpy/mirror/MirrorService.h"
#include "iv/scrcpy/ui/MirrorView.h"
#include "iv/ui/Fonts.h"
#include "iv/ui/Theme.h"
#include "iv/ui/Window.h"

namespace iv::scrcpy {
namespace {

// A changed setting is written 0.5 s after the last change; the frame after
// that writes it.
constexpr uint32_t SETTINGS_WAIT_MS = 600U;

// fputs is used because it cannot throw. The page shows what is printed.
void report(const char* const i_message) {
  try {
    IV_LOG_FATAL("{}", i_message);
  } catch (...) {
    // Logging might throw. fputs is the path that cannot.
  }
  std::fputs("iv_scrcpy_web: ", stderr);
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

using Runtime = mvu::Runtime<MirrorUpdate>;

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
    settings.title = "Scrcpy";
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
      m_screen.afterFrame();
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
        // scrcpy.html has loaded the page's host.js, if any, before this.
        // A browser with no decoder gets no sink: a start then fails.
        m_video(platform::BrowserVideo::isOffered()
                    ? std::make_unique<platform::BrowserVideo>()
                    : nullptr),
        m_mirror(m_link, m_video.get(), readServer(), m_window->waker()),
        m_effects(m_mirror, *m_devices, m_execInbox),
        m_source(m_mirror, *m_devices, m_window->waker()),
        m_backend("iv:default:"),
        m_store(kvstorage::Store::open(m_backend)),
        m_runtime(
            PanelOverlay::startState(&m_store, plugin::PanelSettings::SECTION),
            m_effects, {m_source}, m_window->waker()),
        m_screen(m_video.get()),
        // The plugins of the app, then those that the page fetched before main.
        m_overlay(
            {"/plugins", "/user-plugins"}, m_runtime.dispatcher(), m_execInbox,
            &m_store, plugin::PanelSettings::SECTION,
            [this](const uint32_t i_milliseconds) {
              m_window->redrawWithin(i_milliseconds);
            },
            // Dear ImGui draws under the video's canvas.
            std::make_unique<BrowserOverlayPainter>(m_video.get()),
            // A site's plugins have their files on the site.
            std::make_unique<FetchAssetSource>()),
        m_view(m_screen, &m_overlay) {
    m_look.fonts = i_fonts;
    if (m_video == nullptr) {
      IV_LOG_ERROR("this browser has no VideoDecoder");
    }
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
  std::unique_ptr<platform::BrowserVideo> m_video;  // the mirror feeds it
  MirrorService m_mirror;
  ExecInbox m_execInbox;
  MirrorEffects m_effects;
  MirrorSource m_source;
  // Before the runtime, which starts with whether the plugins' panel is open.
  platform::BrowserKvBackend m_backend;  // the page's localStorage
  kvstorage::Store m_store;              // the choice of the plugins' panel
  Runtime m_runtime;
  WebScreen m_screen;
  PanelOverlay m_overlay;
  MirrorView m_view;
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
}  // namespace iv::scrcpy

// `int` appears only because the language requires it for main().
int main() {
  // Nothing may escape main().
  try {
    return iv::scrcpy::run();
  } catch (const std::exception& error) {
    iv::scrcpy::report(error.what());
  } catch (...) {
    iv::scrcpy::report("unknown error");
  }
  return EXIT_FAILURE;
}
