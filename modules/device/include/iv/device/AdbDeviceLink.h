#pragma once

#include <chrono>
#include <cstddef>
#include <expected>
#include <memory>
#include <mutex>
#include <span>
#include <string>

#include "iv/adb/Transport.h"
#include "iv/base/Error.h"
#include "iv/device/AdbDeviceService.h"
#include "iv/ports/DeviceChannel.h"
#include "iv/ports/DeviceLink.h"
#include "iv/ports/LiveSource.h"
#include "iv/ports/ServerLauncher.h"

namespace iv::device {

// The services of a device through an adb server. Each call opens a connection
// of its own to the server, which is started if it does not run, as the device
// service does.
class AdbDeviceLink final : public ports::DeviceLink {
 public:
  // The transport and the launcher must outlive this object.
  AdbDeviceLink(adb::Transport& i_transport, ports::ServerLauncher& i_launcher,
                const AdbTimes& i_times);
  // i_transport must outlive this object.
  AdbDeviceLink(adb::Transport& i_transport, const AdbTimes& i_times);

  std::expected<void, base::Error> push(
      const std::string& i_serial, const std::span<const std::byte> i_bytes,
      const std::string& i_remotePath) override;

  std::expected<std::unique_ptr<ports::LiveSource>, base::Error> run(
      const std::string& i_serial, const std::string& i_command) override;

  std::expected<std::unique_ptr<ports::DeviceChannel>, base::Error> connect(
      const std::string& i_serial, const std::string& i_socketName) override;

 private:
  // A connection to the device's service, past the handshake of the server.
  std::expected<std::unique_ptr<ports::DeviceChannel>, base::Error> open(
      const std::string& i_serial, const std::string& i_service);

  adb::Transport& m_transport;
  ports::ServerLauncher* m_launcher = nullptr;  // none: nothing to start
  AdbTimes m_times;
  std::mutex m_startMutex;
};

}  // namespace iv::device
