#include "iv/logcat/engine/DeviceFeed.h"

#include <utility>

#include "iv/logcat/engine/LiveInput.h"

namespace iv::logcat {

DeviceFeed::DeviceFeed(std::shared_ptr<Looper> i_looper)
    : m_looper(std::move(i_looper)) {}

void DeviceFeed::devicesChanged(const ports::DeviceSnapshot& i_snapshot) {
  m_looper->post(LiveInput(DevicesChanged{i_snapshot}));
}

}  // namespace iv::logcat
