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

#include "ConfigSettingsParts.h"
#include "FetchAssetSource.h"
#include "ForkStart.h"
#include "LocalWiring.h"
#include "Provider.h"
#include "PruneTask.h"
#include "RailButtons.h"
#include "RemoteWiring.h"
#include "SetSeed.h"
#include "ThemeSettings.h"
#include "WebSystemCalls.h"
#include "WebTempSave.h"
#include "WindowTitle.h"
#include "iv/logcat/app/AppSettings.h"
#include "iv/platform/BrowserRemote.h"
#include "iv/platform/BrowserWindow.h"
#include "iv/platform/PageTitle.h"
#include "iv/platform/RemoteFilePicker.h"
#include "iv/ui/Theme.h"

namespace iv::web {
namespace {

// The key of the fork ticket in the address: logcat-web/#fork=<ticket>.
constexpr const char* FORK_KEY = "fork";
// A frame this long after a change of the settings writes them.
constexpr uint32_t SETTINGS_WAIT_MS = 600U;
// The folder of the plugins' files, in the page's private file system.
constexpr const char* PLUGIN_FILES_FOLDER = "temp-plugin";
// How long the files made for downloads are kept.
constexpr std::chrono::hours SAVES_KEPT{24};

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

// The settings, with those of an import that waited for this start.
kvstorage::Store openSettings(ports::KvBackend& i_backend) {
  kvstorage::Store store = kvstorage::Store::open(i_backend);
  apps::ConfigSettingsParts::applyPending(&store);
  return store;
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
      // The browser always gives a loop.
      m_loop(platform::ProgramLoop::make().value()),
      m_deviceJobs(m_loop->router()),
      m_caches(Provider<platform::OpfsCacheStore>::create()),
      m_pool(Provider<platform::ThreadPool>::create()),
      m_saves(Provider<ports::TempFileStore>::createSaves()),
      m_pluginFiles(PLUGIN_FILES_FOLDER, *m_saves),
      // The page has loaded the page's host.js, if it has one, before this.
      m_wiring(platform::BrowserRemote::isOffered()
                   ? std::unique_ptr<Wiring>(
                         std::make_unique<RemoteWiring>(*m_window))
                   : std::make_unique<LocalWiring>(*m_window, m_loop->router(),
                                                   *m_pool, *m_caches,
                                                   m_pluginFiles, downloads())),
      m_running(m_loop->start()),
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
      m_settings(openSettings(*m_settingsBackend)),
      m_engines(m_wiring->engine(), m_window->waker()),
      m_gate(m_engines),
      m_effects(m_gate, m_host, m_volumes, nullptr, m_wiring->streamer(),
                &m_settings),
      m_source(m_gate),
      m_runtime(logcat::AppSettings::read(&m_settings, apps::SetSeed::make()),
                m_effects, sources(), m_window->waker()),
      m_logcatLink(m_runtime),
      m_links{&m_logcatLink},
      m_linked(m_wiring->devices() != nullptr
                   ? std::span<apps::FeatureLink* const>(m_links)
                   : std::span<apps::FeatureLink* const>()),
      m_barEffects(m_linked, m_wiring->devices(), &m_settings),
      m_bar(barStart(), m_barEffects, barSources(), m_window->waker()),
      m_workers(m_window->waker()),
      // The plugins that ship with the page, then those that it fetched before
      // main. The declared files of these are on the site; a pack is unpacked
      // into the page's file system.
      m_plugins({"/plugins", "/user-plugins"}, m_deviceJobs,
                {.serial = [this]() { return m_bar.state().chosen; },
                 .wake = m_window->waker(),
                 .redrawWithin =
                     [this](const uint32_t i_milliseconds) {
                       m_window->redrawWithin(i_milliseconds);
                     },
                 .packCache = "/plugin-cache"},
                &m_settings, std::make_unique<FetchAssetSource>()),
      m_tempFiles(m_pluginFiles, PLUGIN_FILES_FOLDER, *m_pool,
                  m_window->poster(),
                  WebTempSave::make(m_pluginFiles, downloads(), *m_pool,
                                    m_window->poster(), m_window->waker()),
                  m_plugins.host()),
      m_logAccess(
          m_gate, m_plugins.host(),
          [this]() -> const logcat::AppState& { return m_runtime.state(); },
          [this](logcat::AppMsg i_msg) {
            m_runtime.dispatch(std::move(i_msg));
          }),
      m_configHost(*m_window),
      // Only a page with devices streams, and so only it can fork.
      m_shell({.window = *m_window,
               .plugins = m_plugins,
               .bar = m_bar,
               .logcat = m_runtime,
               .links = m_linked,
               .title = m_title,
               .devices = m_wiring->devices() != nullptr,
               .configHost = m_configHost,
               .settings = &m_settings},
              m_fonts),
      m_logSources({.engines = m_engines,
                    .host = m_plugins.host(),
                    .tempFiles = m_tempFiles,
                    .read = [this]() -> const logcat::AppState& {
                      return m_runtime.state();
                    },
                    .send =
                        [this](logcat::AppMsg i_msg) {
                          m_runtime.dispatch(std::move(i_msg));
                        },
                    .showLog = [this] { m_shell.showLog(); },
                    .wake = m_window->waker()}),
      m_systemAccess(m_plugins.host(), WebSystemCalls::make()),
      m_nav(m_window->waker()),
      m_wake(m_window->waker()) {
  m_plugins.host().setWorkerHelpers(&m_workers);
  m_effects.setSourceSaver(
      [this](const uint64_t i_number) { m_logSources.save(i_number); });
  m_wiring->addVolumes(m_volumes);
  if (platform::BrowserRemote::isOffered()) {
    // The engine of this page is that of its host, whose files it reads.
    m_engines.setRemote(m_wiring->engine());
  }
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
  // The files made for downloads cannot be removed as the browser takes them,
  // as it is not known when it is done: they go at a later start.
  m_pool->post(std::make_unique<apps::PruneTask>(*m_saves, SAVES_KEPT));
  m_tempFiles.prune();
  // A page that is hidden or closed has no more frames to write in.
  emscripten_set_visibilitychange_callback(this, false, onVisibility);
  emscripten_set_beforeunload_callback(this, onBeforeUnload);
}

WebVolumes::Downloads WebApp::downloads() {
  return {*m_saves, Provider<ports::TempFileStore>::savesFolder(), m_download};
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
  std::optional<uint32_t> pressed;  // the button of the site, if one was
  const auto draw = [this, &pressed] {
    // The buttons that the site added. A frame is drawn after each change.
    const std::vector<platform::NavButton>& siteButtons = m_nav.buttons();
    const std::vector<integrated::RailButton> buttons =
        apps::RailButtons::of(siteButtons);
    const apps::LogcatShellFrame frame = m_shell.draw(buttons);
    m_after = frame.logcat;
    if (frame.pressed && *frame.pressed < siteButtons.size()) {
      pressed = siteButtons[*frame.pressed].id;
    }
  };
  m_window->frame(draw);  // never false: a page is not closed from within
  m_logSources.poll();
  // After the frame, since the site's function may do anything.
  if (pressed) {
    platform::BrowserNav::press(*pressed);
  }
  m_settings.tick(std::chrono::steady_clock::now());
  if (m_settings.hasPending()) {
    m_window->redrawWithin(SETTINGS_WAIT_MS);
  }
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
