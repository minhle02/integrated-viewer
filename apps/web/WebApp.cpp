#include "WebApp.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <string>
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
    }
  }

 private:
  platform::OpfsCacheStore& m_caches;
};

// The root folder of the host's files, or none if it offers no listing.
std::filesystem::path hostFolderOf(const platform::RemoteHostFiles* const i_files) {
  if (i_files == nullptr || !platform::RemoteHostFiles::offersList()) {
    return {};
  }
  const std::string folder = platform::RemoteHostFiles::rootFolder();
  return std::u8string(folder.begin(), folder.end());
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
  return app;
}

WebApp::WebApp(apps::FontFiles i_fontFiles,
               std::unique_ptr<ui::Window> i_window, const ui::FontSet i_fonts)
    : m_fontFiles(std::move(i_fontFiles)),
      m_window(std::move(i_window)),
      m_fonts(i_fonts),
      // index.html has loaded the page's host.js, if it has one, before this.
      m_remote(platform::BrowserRemote::isOffered()
                   ? Provider<platform::BrowserRemote>::create()
                   : nullptr),
      m_remotePicker(m_remote ? Provider<platform::RemoteFilePicker>::create()
                              : nullptr),
      m_hostFiles(m_remote && (platform::RemoteHostFiles::offersList() ||
                               platform::RemoteHostFiles::offersSave())
                      ? Provider<platform::RemoteHostFiles>::create()
                      : nullptr),
      m_picked(Provider<platform::PickedFiles>::create()),
      m_picker(Provider<platform::BrowserFilePicker>::create(*m_picked)),
      m_pickedFiles(Provider<ports::FileSystem>::create(*m_picked)),
      m_transport(!m_remote && platform::BrowserTransport::isOffered()
                      ? Provider<adb::Transport>::create()
                      : nullptr),
      m_devices(m_transport
                    ? Provider<ports::DeviceService>::create(*m_transport)
                    : nullptr),
      m_captures(m_transport ? Provider<ports::TempFileStore>::create()
                             : nullptr),
      m_saves(m_captures ? Provider<ports::TempFileStore>::createSaves()
                         : nullptr),
      m_files(Provider<platform::RoutedFileSystem>::create(*m_pickedFiles,
                                                           m_captures.get())),
      m_caches(Provider<platform::OpfsCacheStore>::create()),
      m_pool(Provider<platform::ThreadPool>::create()),
      m_engine(m_remote ? Provider<logcat::Engine>::create(*m_remote,
                                                           m_window->waker())
                        : Provider<logcat::Engine>::create(
                              logcat::Ports{*m_files, *m_pool, m_devices.get(),
                                            m_captures.get(), m_caches.get()},
                              m_window->waker())),
      m_host(
          [this](platform::BrowserFilePicker::Done i_done) {
            if (m_remotePicker) {
              m_remotePicker->choose(std::move(i_done));
            } else {
              m_picker->choose(std::move(i_done));
            }
          },
          *m_window, *m_pool, m_captures.get(),
          Provider<ports::TempFileStore>::folder(), m_saves.get(), &m_download,
          Provider<ports::TempFileStore>::savesFolder(), m_hostFiles.get(),
          hostFolderOf(m_hostFiles.get())),
      m_effects(*m_engine, m_host),
      m_source(*m_engine),
      m_runtime({}, m_effects, {m_source}, m_window->waker()),
      m_wake(m_window->waker()) {
  m_memory.offersDevices = m_devices != nullptr;
  // The captures of earlier streams are a root of the explorer. A browser
  // opens no folder of its own.
  const std::filesystem::path hostFolder = hostFolderOf(m_hostFiles.get());
  m_runtime.dispatch(logcat::ToExplorer{logcat::ExplorerStarted{
      m_host.canOpenFolders(),
      m_captures ? std::optional(Provider<ports::TempFileStore>::folder())
                 : std::nullopt,
      hostFolder.empty() ? std::nullopt : std::optional(hostFolder)}});
  if (m_captures) {
    m_pool->post(std::make_unique<apps::PruneTask>(*m_captures));
  }
  if (m_saves) {
    // The files made for downloads cannot be removed as the browser takes them,
    // as it is not known when it is done: they go at a later start.
    m_pool->post(std::make_unique<apps::PruneTask>(*m_saves,
                                                   std::chrono::hours{24}));
  }
  m_runtime.dispatch(logcat::ToSave{logcat::SaveAvailable{m_host.canSave()}});
  // The browser's caches last only while the app is open. Those of a run that
  // ended are removed now, as the page could not wait for that as it closed.
  m_pool->post(std::make_unique<ClearCachesTask>(*m_caches));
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
