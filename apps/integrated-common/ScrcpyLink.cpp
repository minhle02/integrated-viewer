#include "ScrcpyLink.h"

#include <algorithm>

namespace iv::apps {

bool ScrcpyLink::active() const {
  return scrcpy::MirrorUpdate::isActive(m_runtime.state());
}

std::optional<std::string> ScrcpyLink::chosen() const {
  return m_runtime.state().chosen;
}

bool ScrcpyLink::hasReady(const std::string& i_serial) const {
  return std::ranges::any_of(
      m_runtime.state().devices, [&](const ports::Device& i_device) {
        return i_device.serial == i_serial &&
               i_device.status == ports::DEVICE_STATUS_READY;
      });
}

void ScrcpyLink::choose(const std::string& i_serial) {
  m_runtime.dispatch(scrcpy::DeviceChosen{i_serial});
}

void ScrcpyLink::stop() { m_runtime.dispatch(scrcpy::StopPressed{}); }

}  // namespace iv::apps
