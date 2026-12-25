#pragma once

#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "iv/adb/Transport.h"
#include "iv/base/Error.h"
#include "iv/device/AdbTimes.h"
#include "iv/device/DeviceWatchUpdate.h"
#include "iv/io/DeviceFeature.h"
#include "iv/io/Outbox.h"
#include "iv/io/Router.h"
#include "iv/ports/DeviceService.h"
#include "iv/ports/LiveSource.h"
#include "iv/ports/ServerLauncher.h"

namespace iv::device {

// The devices of an adb server. If the server cannot be reached it is started:
// when a log is opened, on the first try to watch the devices, and on retry.
// Without a launcher there is nothing to start, such as when the server is a
// web host's to run, and the transport's reason is passed on.
//
// The devices are watched by a DeviceWatchUpdate on the device loop, from the
// first listener on. The listeners are told on the loop's thread.
class AdbDeviceService final : public ports::DeviceService {
 public:
  // Adds the watch to the router: before the loop starts, or on the loop's
  // thread. The loop must stop before this object ends. All must outlive it.
  AdbDeviceService(io::Router& o_router, adb::Transport& i_transport,
                   ports::ServerLauncher& i_launcher, const AdbTimes& i_times);
  AdbDeviceService(io::Router& o_router, adb::Transport& i_transport,
                   const AdbTimes& i_times);
  AdbDeviceService(const AdbDeviceService&) = delete;
  AdbDeviceService& operator=(const AdbDeviceService&) = delete;
  AdbDeviceService(AdbDeviceService&&) = delete;
  AdbDeviceService& operator=(AdbDeviceService&&) = delete;
  ~AdbDeviceService() override = default;

  void watch(ports::DeviceListener& i_listener) override;
  void unwatch(ports::DeviceListener& i_listener) override;
  void retry() override;
  std::expected<std::unique_ptr<ports::LiveSource>, base::Error> openLogcat(
      const std::string& i_serial) override;

 private:
  // Tells the listeners of the watch's news. On the loop's thread.
  void publish();

  io::Router& m_router;
  adb::Transport& m_transport;
  ports::ServerLauncher* m_launcher = nullptr;  // none: nothing to start
  AdbTimes m_times;
  std::mutex m_startMutex;  // so that the server is started once at a time

  std::mutex m_listenerMutex;  // also held while the listeners are called
  std::vector<ports::DeviceListener*> m_listeners;
  std::optional<ports::DeviceSnapshot> m_snapshot;  // the last published
  bool m_watching = false;  // the watch was asked to start

  io::Outbox<ports::DeviceSnapshot> m_news;
  io::FeatureHandle<DeviceWatchUpdate> m_watch;
};

}  // namespace iv::device
