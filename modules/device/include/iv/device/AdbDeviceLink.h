#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <mutex>
#include <set>
#include <span>
#include <string>

#include "iv/adb/Transport.h"
#include "iv/base/Error.h"
#include "iv/device/AdbDeviceService.h"
#include "iv/ports/DeviceChannel.h"
#include "iv/ports/DeviceLink.h"
#include "iv/ports/LiveSource.h"
#include "iv/ports/ProcessChannel.h"
#include "iv/ports/ServerLauncher.h"
#include "iv/ports/ShellLink.h"

namespace iv::device {

// The services of a device through an adb server. Each call opens a connection
// of its own to the server, which is started if it does not run, as the device
// service does.
class AdbDeviceLink final : public ports::DeviceLink, public ports::ShellLink {
 public:
  // The transport and the launcher must outlive this object.
  AdbDeviceLink(adb::Transport& i_transport, ports::ServerLauncher& i_launcher,
                const AdbTimes& i_times);
  // i_transport must outlive this object.
  AdbDeviceLink(adb::Transport& i_transport, const AdbTimes& i_times);

  std::expected<void, base::Error> push(const std::string& i_serial,
                                        const base::ByteSource& i_source,
                                        const std::string& i_remotePath,
                                        uint32_t i_mode) override;

  std::expected<std::unique_ptr<ports::LiveSource>, base::Error> run(
      const std::string& i_serial, const std::string& i_command) override;

  std::expected<std::unique_ptr<ports::DeviceChannel>, base::Error> connect(
      const std::string& i_serial, const std::string& i_socketName) override;

  // With shell protocol 2 when the device has "shell_v2", or else as plain
  // shell.
  std::expected<std::unique_ptr<ports::ProcessChannel>, base::Error> spawn(
      const std::string& i_serial, const std::string& i_command) override;

  std::expected<std::unique_ptr<ports::DeviceChannel>, base::Error> connectTcp(
      const std::string& i_serial, uint16_t i_port) override;

  std::expected<std::set<std::string>, base::Error> features(
      const std::string& i_serial) override;

  std::expected<std::unique_ptr<ports::ShellChannel>, base::Error> openShell(
      const std::string& i_serial, const ports::ShellSpec& i_spec) override;

  std::expected<std::string, base::Error> restartAdbd(
      const std::string& i_serial, const ports::AdbdUser i_user) override;

  std::expected<bool, base::Error> waitForDisconnect(
      const std::string& i_serial,
      const std::chrono::milliseconds i_timeout) override;

  std::expected<bool, base::Error> waitForDevice(
      const std::string& i_serial,
      const std::chrono::milliseconds i_timeout) override;

 private:
  // A connection to the device's service, past the handshake of the server.
  std::expected<std::unique_ptr<ports::DeviceChannel>, base::Error> open(
      const std::string& i_serial, const std::string& i_service);

  // A connection to a service of the server itself, such as the features of a
  // device, past the handshake.
  std::expected<std::unique_ptr<ports::DeviceChannel>, base::Error> openHost(
      const std::string& i_service);

  // Waits for the second OKAY of a wait service.
  std::expected<bool, base::Error> waitFor(
      const std::string& i_service, const std::chrono::milliseconds i_timeout);

  adb::Transport& m_transport;
  ports::ServerLauncher* m_launcher = nullptr;  // none: nothing to start
  AdbTimes m_times;
  std::mutex m_startMutex;
};

}  // namespace iv::device
