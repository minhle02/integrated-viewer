#include "iv/integrated/app/DeviceBarSource.h"

#include <mutex>
#include <utility>

namespace iv::integrated {

DeviceBarSource::DeviceBarSource(ports::DeviceService& o_devices,
                                 std::function<void()> i_wake)
    : m_devices(o_devices), m_wake(std::move(i_wake)) {
  m_devices.watch(*this);
}

DeviceBarSource::~DeviceBarSource() { m_devices.unwatch(*this); }

void DeviceBarSource::poll(const mvu::Dispatch<IntegratedMsg>& i_dispatch) {
  std::optional<ports::DeviceSnapshot> snapshot;
  {
    const std::lock_guard lock(m_mutex);
    snapshot = std::exchange(m_snapshot, std::nullopt);
  }
  if (snapshot) {
    i_dispatch.send(DevicesChanged{std::move(*snapshot)});
  }
}

void DeviceBarSource::devicesChanged(const ports::DeviceSnapshot& i_snapshot) {
  {
    const std::lock_guard lock(m_mutex);
    m_snapshot = i_snapshot;
  }
  m_wake();
}

}  // namespace iv::integrated
