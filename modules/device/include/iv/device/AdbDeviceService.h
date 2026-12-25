#pragma once

#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "iv/device/AdbTimes.h"
#include "iv/device/DeviceWatchUpdate.h"
#include "iv/io/DeviceFeature.h"
#include "iv/io/Outbox.h"
#include "iv/io/Router.h"
#include "iv/ports/DeviceService.h"
#include "iv/ports/ServerLauncher.h"

namespace iv::device {

// The devices of an adb server. If the server cannot be reached the watch
// starts it: on the first try to watch the devices, and on retry. Without a
// launcher there is nothing to start, such as when the server is a web host's
// to run, and the watch reports why the server cannot be reached.
//
// The devices are watched by a DeviceWatchUpdate on the device loop, from the
// first listener on. The listeners are told on the loop's thread.
class AdbDeviceService final : public ports::DeviceService {
 public:
  // Adds the watch to the router: before the loop starts, or on the loop's
  // thread. The loop must stop before this object ends. All must outlive it.
  AdbDeviceService(io::Router& o_router, ports::ServerLauncher& i_launcher,
                   const AdbTimes& i_times);
  AdbDeviceService(io::Router& o_router, const AdbTimes& i_times);
  AdbDeviceService(const AdbDeviceService&) = delete;
  AdbDeviceService& operator=(const AdbDeviceService&) = delete;
  AdbDeviceService(AdbDeviceService&&) = delete;
  AdbDeviceService& operator=(AdbDeviceService&&) = delete;
  ~AdbDeviceService() override = default;

  void watch(ports::DeviceListener& i_listener) override;
  void unwatch(ports::DeviceListener& i_listener) override;
  void retry() override;

 private:
  // Tells the listeners of the watch's news. On the loop's thread.
  void publish();

  io::Router& m_router;
  ports::ServerLauncher* m_launcher = nullptr;  // none: nothing to start
  AdbTimes m_times;

  std::mutex m_listenerMutex;  // also held while the listeners are called
  std::vector<ports::DeviceListener*> m_listeners;
  std::optional<ports::DeviceSnapshot> m_snapshot;  // the last published
  bool m_watching = false;  // the watch was asked to start

  io::Outbox<ports::DeviceSnapshot> m_news;
  io::FeatureHandle<DeviceWatchUpdate> m_watch;
};

}  // namespace iv::device
