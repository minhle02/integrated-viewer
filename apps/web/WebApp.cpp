#include "WebApp.h"

#include <cstdint>
#include <utility>

#include "Provider.h"
#include "PruneTask.h"
#include "iv/platform/BrowserTransport.h"
#include "iv/ui/Theme.h"

namespace iv::web {
namespace {

ui::ThemeMode modeOf(const logcat::ThemeChoice i_choice,
                     const ui::Window& i_window) {
  if (i_choice == logcat::THEME_CHOICE_DARK) {
    return ui::THEME_MODE_DARK;
  }
  if (i_choice == logcat::THEME_CHOICE_LIGHT) {
    return ui::THEME_MODE_LIGHT;
  }
  return i_window.systemPrefersDark() ? ui::THEME_MODE_DARK
                                      : ui::THEME_MODE_LIGHT;
}

}  // namespace

std::expected<std::unique_ptr<WebApp>, base::Error> WebApp::create() {
  auto fontFiles = apps::BundledFonts::open();
  if (!fontFiles) {
    return std::unexpected(fontFiles.error());
  }
  auto window = Provider<ui::Window>::create();
  if (!window) {
    return std::unexpected(window.error());
  }
  const auto fonts = ui::Fonts::load(apps::BundledFonts::data(*fontFiles));
  if (!fonts) {
    return std::unexpected(fonts.error());
  }
  // Not make_unique, since the constructor is private.
  std::unique_ptr<WebApp> app(
      new WebApp(std::move(*fontFiles), std::move(*window), *fonts));
  app->m_thread.start();
  return app;
}

WebApp::WebApp(apps::FontFiles i_fontFiles,
               std::unique_ptr<ui::Window> i_window, const ui::FontSet i_fonts)
    : m_fontFiles(std::move(i_fontFiles)),
      m_window(std::move(i_window)),
      m_fonts(i_fonts),
      m_picked(Provider<platform::PickedFiles>::create()),
      m_picker(Provider<platform::BrowserFilePicker>::create(*m_picked)),
      m_files(Provider<ports::FileSystem>::create(*m_picked)),
      // index.html has loaded the page's host.js, if it has one, before this.
      m_transport(platform::BrowserTransport::isOffered()
                      ? Provider<adb::Transport>::create()
                      : nullptr),
      m_devices(m_transport
                    ? Provider<ports::DeviceService>::create(*m_transport)
                    : nullptr),
      m_captures(m_transport ? Provider<ports::TempFileStore>::create()
                             : nullptr),
      m_pool(Provider<platform::ThreadPool>::create()),
      m_looper(std::make_shared<logcat::Looper>()),
      m_session(Provider<logcat::Session>::create(
          logcat::Ports{*m_files, *m_pool, m_devices.get(), m_captures.get()},
          m_looper, m_window->waker())),
      m_input(Provider<logcat::InputManager>::create(*m_looper)),
      m_thread(*m_looper, *m_session),
      m_host(*m_picker, *m_window),
      m_effects(*m_input, m_host),
      m_source(*m_session),
      m_runtime({}, m_effects, {m_source}, m_window->waker()),
      m_wake(m_window->waker()) {
  m_memory.offersDevices = m_devices != nullptr;
  if (m_captures) {
    m_pool->post(std::make_unique<apps::PruneTask>(*m_captures));
  }
}

void WebApp::tick() {
  const auto draw = [this] {
    m_runtime.step();
    const ui::ThemeMode mode = modeOf(m_memory.top.theme, *m_window);
    ui::Theme::apply(mode);
    m_after = logcat::AppView::draw(m_runtime.state(), {mode, m_fonts},
                                    m_memory, m_runtime.dispatcher());
  };
  m_window->frame(draw);  // never false: a page is not closed from within
  if (m_after.animating) {
    m_wake();
  }
  if (m_after.redrawAfter) {
    m_window->redrawWithin(
        static_cast<uint32_t>(*m_after.redrawAfter * 1000.0) + 1U);
  }
}

}  // namespace iv::web
