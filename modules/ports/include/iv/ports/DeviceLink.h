#pragma once

#include <cstddef>
#include <expected>
#include <memory>
#include <span>
#include <string>

#include "iv/base/Error.h"
#include "iv/ports/DeviceChannel.h"
#include "iv/ports/LiveSource.h"

namespace iv::ports {

// The services of a device other than its log: copying a file to it, running a
// command, and reaching a socket of it. Any thread may call it. Each call may
// take seconds, so none is for the UI thread.
class DeviceLink {
 public:
  virtual ~DeviceLink() = default;

  // Writes i_bytes to i_remotePath, as a file that its owner can read and
  // write, and others can read.
  virtual std::expected<void, base::Error> push(
      const std::string& i_serial, const std::span<const std::byte> i_bytes,
      const std::string& i_remotePath) = 0;

  // Runs a command in the device's shell. The source gives what it writes.
  // Ending the source ends the connection, and the command with it.
  virtual std::expected<std::unique_ptr<LiveSource>, base::Error> run(
      const std::string& i_serial, const std::string& i_command) = 0;

  // Connects to a Unix socket in the abstract namespace of the device. It fails
  // if nothing listens there, and the caller may try again.
  virtual std::expected<std::unique_ptr<DeviceChannel>, base::Error> connect(
      const std::string& i_serial, const std::string& i_socketName) = 0;
};

}  // namespace iv::ports
