#pragma once

#include <chrono>
#include <cstdint>
#include <expected>
#include <memory>
#include <set>
#include <string>

#include "iv/base/Error.h"
#include "iv/ports/LiveSource.h"
#include "iv/ports/ShellChannel.h"

namespace iv::ports {

// What a shell is opened with.
struct ShellSpec {
  std::string term = "xterm-256color";
  uint16_t cols = 80U;
  uint16_t rows = 24U;
};

// The user that the device's adb daemon runs as.
enum AdbdUser : uint8_t {
  ADBD_USER_ROOT = 0,
  ADBD_USER_SHELL,
  ADBD_USER_MAX,
};

// The shell of a device, and its adb daemon. Any thread may call it. Each call
// may take seconds, so none is for the UI thread.
class ShellLink {
 public:
  virtual ~ShellLink() = default;

  // What the device can do, such as "shell_v2".
  virtual std::expected<std::set<std::string>, base::Error> features(
      const std::string& i_serial) = 0;

  // An interactive shell on a pty, with shell protocol 2.
  virtual std::expected<std::unique_ptr<ShellChannel>, base::Error> openShell(
      const std::string& i_serial, const ShellSpec& i_spec) = 0;

  // A command with no pty. The source gives what it writes.
  virtual std::expected<std::unique_ptr<LiveSource>, base::Error> run(
      const std::string& i_serial, const std::string& i_command) = 0;

  // Asks the daemon to restart as root, or as the shell user. Gives the
  // daemon's answer, such as "restarting adbd as root".
  virtual std::expected<std::string, base::Error> restartAdbd(
      const std::string& i_serial, const AdbdUser i_user) = 0;

  // False if the time ran out.
  virtual std::expected<bool, base::Error> waitForDisconnect(
      const std::string& i_serial,
      const std::chrono::milliseconds i_timeout) = 0;
  virtual std::expected<bool, base::Error> waitForDevice(
      const std::string& i_serial,
      const std::chrono::milliseconds i_timeout) = 0;
};

}  // namespace iv::ports
