#include "iv/device/AdbDeviceService.h"

#include <algorithm>
#include <utility>

#include "AdbConnect.h"
#include "Shake.h"
#include "StreamChannel.h"
#include "iv/adb/Handshake.h"
#include "iv/adb/ServiceName.h"
#include "iv/base/Log.h"

namespace iv::device {

AdbDeviceService::AdbDeviceService(io::Router& o_router,
                                   adb::Transport& i_transport,
                                   ports::ServerLauncher& i_launcher,
                                   const AdbTimes& i_times)
    : m_router(o_router),
      m_transport(i_transport),
      m_launcher(&i_launcher),
      m_times(i_times),
      m_news([this] { publish(); }),
      m_watch(o_router.add<DeviceWatchUpdate>(
          m_news, [this](io::Reply<DeviceWatchMsg> i_self) {
            return DeviceWatchUpdate::initial(std::move(i_self), m_times,
                                              m_launcher, &m_startMutex);
          })) {}

AdbDeviceService::AdbDeviceService(io::Router& o_router,
                                   adb::Transport& i_transport,
                                   const AdbTimes& i_times)
    : m_router(o_router),
      m_transport(i_transport),
      m_times(i_times),
      m_news([this] { publish(); }),
      m_watch(o_router.add<DeviceWatchUpdate>(
          m_news, [this](io::Reply<DeviceWatchMsg> i_self) {
            return DeviceWatchUpdate::initial(std::move(i_self), m_times,
                                              nullptr, &m_startMutex);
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

std::expected<std::unique_ptr<ports::LiveSource>, base::Error>
AdbDeviceService::openLogcat(const std::string& i_serial) {
  auto stream = AdbConnect::open(m_transport, m_launcher, m_startMutex, true);
  if (!stream) {
    IV_LOG_WARNING("cannot connect to adb for device {}: {}", i_serial,
                   stream.error().message);
    return std::unexpected(std::move(stream.error()));
  }
  adb::Handshake handshake(
      {adb::ServiceName::transport(i_serial), adb::ServiceName::logcat()});
  auto first = Shake::run(**stream, handshake, m_times.reply);
  if (!first) {
    IV_LOG_WARNING("logcat handshake failed for device {}: {}", i_serial,
                   first.error().message);
    return std::unexpected(std::move(first.error()));
  }
  return std::make_unique<StreamChannel>(std::move(*stream), std::move(*first));
}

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
