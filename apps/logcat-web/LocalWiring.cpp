#include "LocalWiring.h"

#include <chrono>
#include <filesystem>
#include <utility>
#include <vector>

#include "Provider.h"
#include "PruneTask.h"
#include "WebVolumes.h"
#include "iv/platform/BrowserTransport.h"
#include "iv/ports/FileRefs.h"

namespace iv::web {

LocalWiring::LocalWiring(ui::Window& i_window, platform::ThreadPool& i_pool,
                         platform::OpfsCacheStore& i_caches)
    : m_window(i_window),
      m_pool(i_pool),
      m_picked(Provider<platform::PickedFiles>::create()),
      m_picker(Provider<platform::BrowserFilePicker>::create(*m_picked)),
      m_pickedFiles(Provider<ports::FileSystem>::create(*m_picked)),
      m_devices(makeDeviceParts(i_window.waker())),
      m_files(Provider<platform::RoutedFileSystem>::create(
          *m_pickedFiles, m_devices ? m_devices->captures.get() : nullptr)) {
  m_engine = Provider<logcat::Engine>::create(
      logcat::Ports{*m_files, m_pool,
                    m_devices ? m_devices->streamer.get() : nullptr, &i_caches},
      m_window.waker());
  if (m_devices) {
    m_pool.post(std::make_unique<apps::PruneTask>(*m_devices->captures));
    // The files made for downloads cannot be removed as the browser takes them,
    // as it is not known when it is done: they go at a later start.
    m_pool.post(std::make_unique<apps::PruneTask>(*m_devices->saves,
                                                  std::chrono::hours{24}));
  }
}

void LocalWiring::chooseFiles(logcat::Host::FilesDone i_done) {
  // What the browser's chooser gives are the user's own files.
  m_picker->choose([done = std::move(i_done)](
                       const std::vector<std::filesystem::path>& i_paths) {
    done(ports::FileRefs::of(ports::VOLUME_ID_FILES, i_paths));
  });
}

// A browser opens no folder of its own: the explorer shows only the captures of
// earlier streams.
void LocalWiring::addVolumes(logcat::Volumes& o_volumes) {
  if (!m_devices) {
    return;
  }
  WebVolumes::addCaptures(
      o_volumes, *m_devices->captures, Provider<ports::TempFileStore>::folder(),
      {*m_devices->saves, Provider<ports::TempFileStore>::savesFolder(),
       m_download},
      m_pool, m_window.poster(), m_window.waker());
}

std::optional<LocalWiring::DeviceParts> LocalWiring::makeDeviceParts(
    std::function<void()> i_wake) {
  if (!platform::BrowserTransport::isOffered()) {
    return std::nullopt;
  }
  DeviceParts parts;
  parts.transport = Provider<adb::Transport>::create();
  parts.loop = platform::ProgramLoop::make().value();
  parts.service = Provider<ports::DeviceService>::create(parts.loop->router(),
                                                         *parts.transport);
  parts.captures = Provider<ports::TempFileStore>::create();
  parts.saves = Provider<ports::TempFileStore>::createSaves();
  parts.streamer = Provider<logcat::CaptureService>::create(
      parts.loop->router(), *parts.service, *parts.captures,
      std::move(i_wake));
  parts.running.emplace(parts.loop->start());
  return parts;
}

}  // namespace iv::web
