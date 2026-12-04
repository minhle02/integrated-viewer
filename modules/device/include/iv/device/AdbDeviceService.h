#pragma once

#include <chrono>
#include <condition_variable>
#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "iv/adb/Transport.h"
#include "iv/base/Error.h"
#include "iv/ports/DeviceService.h"
#include "iv/ports/LiveSource.h"
#include "iv/ports/ServerLauncher.h"

namespace iv::device {

struct AdbTimes {
  // Before the server is tried again after it was lost: this, then twice as
  // long each time, up to the longest.
  std::chrono::milliseconds firstPause{500};
  std::chrono::milliseconds longestPause{8000};
  // How long the server may take to answer a request.
  std::chrono::milliseconds reply{10000};
};

// The devices of an adb server. If the server cannot be reached it is started:
// when a log is opened, on the first try to watch the devices, and on retry.
// Without a launcher there is nothing to start, such as when the server is a
// web host's to run, and the transport's reason is passed on.
//
// The devices are watched on a thread of its own, which starts with the first
// listener.
class AdbDeviceService final : public ports::DeviceService {
 public:
  // Both must outlive this object.
  AdbDeviceService(adb::Transport& i_transport,
                   ports::ServerLauncher& i_launcher, const AdbTimes& i_times);
  // i_transport must outlive this object.
  AdbDeviceService(adb::Transport& i_transport, const AdbTimes& i_times);
  AdbDeviceService(const AdbDeviceService&) = delete;
  AdbDeviceService& operator=(const AdbDeviceService&) = delete;
  // Stops watching. It waits for a server that is being started.
  ~AdbDeviceService() override;

  void watch(ports::DeviceListener& i_listener) override;
  void unwatch(ports::DeviceListener& i_listener) override;
  void retry() override;
  std::expected<std::unique_ptr<ports::LiveSource>, base::Error> openLogcat(
      const std::string& i_serial) override;

 private:
  // Opens a stream. If that fails and i_mayStart, starts the server and tries
  // once more.
  std::expected<std::unique_ptr<adb::Stream>, base::Error> connect(
      const bool i_mayStart);

  // What the watching thread does until it is asked to stop.
  void watchDevices();

  // Publishes the lists of one connection to the server, until it fails or the
  // service stops, and says why. Sets o_listed once a list has arrived.
  base::Error follow(const bool i_mayStart, bool& o_listed);

  // Makes the stream the one that stopping cancels. False if already stopping.
  bool hold(adb::Stream& i_stream);
  void release();

  void publish(ports::DeviceSnapshot i_snapshot);

  bool isStopping();

  adb::Transport& m_transport;
  ports::ServerLauncher* m_launcher = nullptr;  // none: nothing to start
  AdbTimes m_times;
  std::mutex m_startMutex;  // so that the server is started once at a time

  std::mutex m_listenerMutex;  // also held while the listeners are called
  std::vector<ports::DeviceListener*> m_listeners;
  std::optional<ports::DeviceSnapshot> m_snapshot;  // the last published

  std::mutex m_mutex;  // guards the state of the watching thread
  std::condition_variable m_wake;
  adb::Stream* m_watched = nullptr;  // the stream being read for devices
  bool m_stopping = false;
  bool m_retry = false;

  std::jthread m_thread;  // last, so that it ends before what it uses
};

}  // namespace iv::device
