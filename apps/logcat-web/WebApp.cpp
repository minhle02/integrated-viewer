#include "WebApp.h"

#include <emscripten/html5.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "ForkStart.h"
#include "HandOver.h"
#include "LocalWiring.h"
#include "LogcatWindow.h"
#include "Provider.h"
#include "RemoteWiring.h"
#include "ThemeSettings.h"
#include "WindowTitle.h"
#include "iv/logcat/app/AppSettings.h"
#include "iv/menubar/ui/MenuBarView.h"
#include "iv/platform/BrowserRemote.h"
#include "iv/platform/BrowserWindow.h"
#include "iv/platform/PageTitle.h"
#include "iv/platform/RemoteFilePicker.h"
#include "iv/ui/Theme.h"

namespace iv::web {
namespace {

// The key of the fork ticket in the address: logcat.html#fork=<ticket>.
constexpr const char* FORK_KEY = "fork";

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

// The page is the app, which is never destroyed, so the pointer is always good.
// `int` is the type of the event number in the callbacks' signatures.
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

}  // namespace

std::expected<std::unique_ptr<WebApp>, base::Error> WebApp::create() {
  auto fontFiles = apps::BundledFonts::open();
  if (!fontFiles) {
    return std::unexpected(fontFiles.error());
  }
  // The site sets the title before the page starts.
  std::optional<std::string> title = platform::PageTitle::read();
  auto window = Provider<ui::Window>::create(
      apps::WindowTitle::of(title, "Integrated Viewer"));
  if (!window) {
    return std::unexpected(window.error());
  }
  const auto fonts = ui::Fonts::load(apps::BundledFonts::data(*fontFiles));
  if (!fonts) {
    return std::unexpected(fonts.error());
  }
  // Not make_unique, since the constructor is private.
  std::unique_ptr<WebApp> app(new WebApp(
      std::move(*fontFiles), std::move(*window), *fonts, std::move(title)));
  return app;
}

WebApp::WebApp(apps::FontFiles i_fontFiles,
               std::unique_ptr<ui::Window> i_window, const ui::FontSet i_fonts,
               std::optional<std::string> i_title)
    : m_fontFiles(std::move(i_fontFiles)),
      m_window(std::move(i_window)),
      m_fonts(i_fonts),
      m_title(std::move(i_title).value_or(std::string())),
      m_caches(Provider<platform::OpfsCacheStore>::create()),
      m_pool(Provider<platform::ThreadPool>::create()),
      // logcat.html has loaded the page's host.js, if it has one, before this.
      m_wiring(
          platform::BrowserRemote::isOffered()
              ? std::unique_ptr<Wiring>(
                    std::make_unique<RemoteWiring>(*m_window))
              : std::make_unique<LocalWiring>(*m_window, *m_pool, *m_caches)),
      m_ticket(forkTicket()),
      m_host(
          [this](logcat::Host::FilesDone i_done) {
            m_wiring->chooseFiles(std::move(i_done));
          },
          *m_window,
          // A new tab of this page, in the frame of the click.
          [](const std::string& i_ticket) {
            return platform::BrowserWindow::openPage(std::string(FORK_KEY) +
                                                     "=" + i_ticket);
          }),
      m_settingsBackend(Provider<ports::KvBackend>::create("default")),
      m_settings(kvstorage::Store::open(*m_settingsBackend)),
      m_effects(m_wiring->engine(), m_host, m_volumes, nullptr,
                m_wiring->streamer(), &m_settings),
      m_source(m_wiring->engine()),
      m_runtime(logcat::AppSettings::read(&m_settings), m_effects, sources(),
                m_window->waker()),
      m_logcatLink(m_runtime),
      m_links{&m_logcatLink},
      m_linked(m_wiring->devices() != nullptr
                   ? std::span<apps::FeatureLink* const>(m_links)
                   : std::span<apps::FeatureLink* const>()),
      m_barEffects(m_linked, m_wiring->devices(), &m_settings),
      m_bar(barStart(), m_barEffects, barSources(), m_window->waker()),
      m_wake(m_window->waker()) {
  // Only a page with devices streams, and so only it can fork.
  m_memory.offers.devices = m_wiring->devices() != nullptr;
  m_memory.offers.newWindow = m_memory.offers.devices;
  m_wiring->addVolumes(m_volumes);
  // Only a page with a remote engine can ask to choose files at start.
  const bool chooseFiles = platform::BrowserRemote::isOffered() &&
                           platform::RemoteFilePicker::openFilesAtStart();
  m_runtime.dispatch(logcat::AppStarted{m_volumes.specs(), chooseFiles});
  // A fork goes on from the log of the tab that opened it.
  if (m_ticket) {
    apps::ForkStart::check(*m_ticket, *m_wiring->captures(), *m_pool,
                           m_window->poster(), m_runtime.dispatcher());
  }
  // The browser's caches last only while the app is open. Those of a run that
  // ended are removed now, as the page could not wait for that as it closed.
  m_pool->post(std::make_unique<ClearCachesTask>(*m_caches));
  // A page that is hidden or closed has no more frames to write in.
  emscripten_set_visibilitychange_callback(this, false, onVisibility);
  emscripten_set_beforeunload_callback(this, onBeforeUnload);
}

std::vector<std::reference_wrapper<mvu::Source<logcat::AppMsg>>>
WebApp::sources() {
  std::vector<std::reference_wrapper<mvu::Source<logcat::AppMsg>>> sources{
      m_source};
  if (logcat::Streamer* const streamer = m_wiring->streamer()) {
    sources.emplace_back(m_streamSource.emplace(*streamer));
  }
  return sources;
}

std::vector<std::reference_wrapper<mvu::Source<menubar::MenuBarMsg>>>
WebApp::barSources() {
  std::vector<std::reference_wrapper<mvu::Source<menubar::MenuBarMsg>>> sources;
  if (ports::DeviceService* const devices = m_wiring->devices()) {
    sources.emplace_back(m_barSource.emplace(*devices, m_window->waker()));
  }
  return sources;
}

std::optional<logcat::ForkTicket> WebApp::forkTicket() const {
  // Taken out of the address on every page, so that a reload does not find it.
  const auto text = platform::BrowserWindow::takeFragment(FORK_KEY);
  if (!text || m_wiring->captures() == nullptr) {
    return std::nullopt;
  }
  return apps::ForkStart::read(*text);
}

menubar::MenuBarState WebApp::barStart() const {
  menubar::MenuBarState state = apps::ForkStart::bar(m_ticket);
  if (const auto theme = apps::ThemeSettings::read(&m_settings)) {
    state.theme = std::string(ui::Theme::palette(*theme).name);
  }
  return state;
}

void WebApp::tick() {
  const auto draw = [this] {
    m_runtime.step();
    m_bar.step();
    apps::HandOver::run(m_bar.state(), m_linked, m_bar.dispatcher());
    const ui::ThemeId theme = menubar::MenuBarView::themeOf(
        m_bar.state().theme, m_window->systemPrefersDark());
    ui::Theme::apply(theme);
    m_after = apps::LogcatWindow::draw(
        {.bar = m_bar.state(),
         .logcat = m_runtime.state(),
         .devices = m_memory.offers.devices,
         .title = m_title},
        {theme, m_fonts}, m_memory, m_bar.dispatcher(), m_runtime.dispatcher());
  };
  m_window->frame(draw);  // never false: a page is not closed from within
  m_settings.tick(std::chrono::steady_clock::now());
  if (m_after.animating) {
    m_wake();
  }
  if (m_after.redrawAfter) {
    m_window->redrawWithin(
        static_cast<uint32_t>(*m_after.redrawAfter * 1000.0) + 1U);
  }
}

void WebApp::flushSettings() { m_settings.flush(); }

}  // namespace iv::web
