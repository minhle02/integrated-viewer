#include "RemoteWiring.h"

#include <filesystem>
#include <utility>
#include <vector>

#include "Provider.h"
#include "WebVolumes.h"
#include "iv/ports/FileRefs.h"

namespace iv::web {

RemoteWiring::RemoteWiring(ui::Window& i_window)
    : m_window(i_window),
      m_remote(Provider<platform::BrowserRemote>::create()),
      m_picker(Provider<platform::RemoteFilePicker>::create()),
      m_hostFiles(Provider<platform::RemoteHostFiles>::create()),
      m_engine(Provider<logcat::Engine>::create(*m_remote, i_window.waker())) {}

void RemoteWiring::chooseFiles(logcat::Host::FilesDone i_done) {
  // The names the host gives are of its own files.
  m_picker->choose([done = std::move(i_done)](
                       const std::vector<std::filesystem::path>& i_paths) {
    done(ports::FileRefs::of(ports::VOLUME_ID_HOST, i_paths));
  });
}

// The host's files are shown if it offers a listing of them.
void RemoteWiring::addVolumes(logcat::Volumes& o_volumes) {
  WebVolumes::addHost(o_volumes, *m_hostFiles, m_window.waker());
}

}  // namespace iv::web
