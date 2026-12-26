#include "WindowPlugins.h"

#include <utility>

namespace iv::apps {

WindowPlugins::WindowPlugins(std::vector<std::filesystem::path> i_folders,
                             adbdevicejobs::AdbDeviceJobsHub& o_jobs,
                             Window i_window,
                             std::unique_ptr<plugin::AssetSource> i_assets)
    : m_redrawWithin(std::move(i_window.redrawWithin)),
      m_adb(o_jobs, std::move(i_window.serial), std::move(i_window.wake)),
      m_host(std::move(i_folders), {}, std::move(i_assets)) {
  m_host.setAdbDeviceChannel(&m_adb);
}

void WindowPlugins::tick() {
  m_host.tick();
  if (const auto wake = m_host.nextWake(); wake && m_redrawWithin) {
    m_redrawWithin(static_cast<uint32_t>(wake->count()));
  }
}

}  // namespace iv::apps
