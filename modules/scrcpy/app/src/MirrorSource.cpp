#include "iv/scrcpy/app/MirrorSource.h"

#include <utility>

namespace iv::scrcpy {

MirrorSource::MirrorSource(Mirror& o_mirror, ports::DeviceService& o_devices,
                           std::function<void()> i_wake)
    : m_mirror(o_mirror), m_devices(o_devices), m_wake(std::move(i_wake)) {
  m_devices.watch(*this);
}

MirrorSource::~MirrorSource() { m_devices.unwatch(*this); }

void MirrorSource::poll(const mvu::Dispatch<MirrorMsg>& i_dispatch) {
  std::optional<ports::DeviceSnapshot> snapshot;
  {
    const std::lock_guard lock(m_mutex);
    snapshot = std::exchange(m_snapshot, std::nullopt);
  }
  if (snapshot) {
    i_dispatch.send(DevicesChanged{std::move(*snapshot)});
  }
  for (MirrorEvent& event : m_mirror.drain()) {
    i_dispatch.send(FromMirror{std::move(event)});
  }
}

void MirrorSource::devicesChanged(const ports::DeviceSnapshot& i_snapshot) {
  {
    const std::lock_guard lock(m_mutex);
    m_snapshot = i_snapshot;
  }
  m_wake();
}

}  // namespace iv::scrcpy
