#include "iv/device/AdbDeviceService.h"

#include <algorithm>
#include <utility>

namespace iv::device {

AdbDeviceService::AdbDeviceService(io::Router& o_router,
                                   ports::ServerLauncher& i_launcher,
                                   const AdbTimes& i_times)
    : m_router(o_router),
      m_launcher(&i_launcher),
      m_times(i_times),
      m_news([this] { publish(); }),
      m_watch(o_router.add<DeviceWatchUpdate>(
          m_news, [this](io::Reply<DeviceWatchMsg> i_self) {
            return DeviceWatchUpdate::initial(std::move(i_self), m_times,
                                              m_launcher->startCommand());
          })) {}

AdbDeviceService::AdbDeviceService(io::Router& o_router,
                                   const AdbTimes& i_times)
    : m_router(o_router),
      m_times(i_times),
      m_news([this] { publish(); }),
      m_watch(o_router.add<DeviceWatchUpdate>(
          m_news, [this](io::Reply<DeviceWatchMsg> i_self) {
            return DeviceWatchUpdate::initial(std::move(i_self), m_times,
                                              std::nullopt);
          })) {}

void AdbDeviceService::watch(ports::DeviceListener& i_listener) {
  const std::lock_guard lock(m_listenerMutex);
  m_listeners.push_back(&i_listener);
  if (m_snapshot) {
    i_listener.devicesChanged(*m_snapshot);
  }
  if (!m_watching) {
    m_watching = true;
    m_router.post(m_watch, WatchDevices{});
  }
}

void AdbDeviceService::unwatch(ports::DeviceListener& i_listener) {
  const std::lock_guard lock(m_listenerMutex);
  std::erase(m_listeners, &i_listener);
}

void AdbDeviceService::retry() { m_router.post(m_watch, RetryDevices{}); }

void AdbDeviceService::publish() {
  for (ports::DeviceSnapshot& snapshot : m_news.drain()) {
    const std::lock_guard lock(m_listenerMutex);
    m_snapshot = std::move(snapshot);
    for (ports::DeviceListener* const listener : m_listeners) {
      listener->devicesChanged(*m_snapshot);
    }
  }
}

}  // namespace iv::device
