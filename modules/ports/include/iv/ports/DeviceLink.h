#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>

#include "iv/base/ByteSource.h"
#include "iv/base/Error.h"
#include "iv/ports/DeviceChannel.h"
#include "iv/ports/LiveSource.h"
#include "iv/ports/ProcessChannel.h"

namespace iv::ports {

// The services of a device other than its log: copying a file to it, running a
// command, and reaching a socket of it. Any thread may call it. Each call may
// take seconds, so none is for the UI thread.
class DeviceLink {
 public:
  virtual ~DeviceLink() = default;

  // A file that its owner can read and write, and others can read.
  static constexpr uint32_t PLAIN_FILE_MODE = 0644U;

  // Writes the bytes of i_source to i_remotePath, as a file with the
  // permissions i_mode, such as PLAIN_FILE_MODE. Reads i_source in pieces of
  // 64 KB, so a large file is never all in memory. Fails if a read of i_source
  // gives no bytes before its size.
  virtual std::expected<void, base::Error> push(
      const std::string& i_serial, const base::ByteSource& i_source,
      const std::string& i_remotePath, uint32_t i_mode) = 0;

  // Runs a command in the device's shell. The source gives what it writes.
  // Ending the source ends the connection, and the command with it.
  virtual std::expected<std::unique_ptr<LiveSource>, base::Error> run(
      const std::string& i_serial, const std::string& i_command) = 0;

  // Connects to a Unix socket in the abstract namespace of the device. It fails
  // if nothing listens there, and the caller may try again.
  virtual std::expected<std::unique_ptr<DeviceChannel>, base::Error> connect(
      const std::string& i_serial, const std::string& i_socketName) = 0;

  // Runs a command with no pty, whose input and two outputs stay open until
  // it ends. With shell protocol 2, its errors and its exit code come apart.
  virtual std::expected<std::unique_ptr<ProcessChannel>, base::Error> spawn(
      const std::string& i_serial, const std::string& i_command) = 0;

  // Connects to a TCP port of the device, on the device's own side. It fails
  // if nothing listens there.
  virtual std::expected<std::unique_ptr<DeviceChannel>, base::Error> connectTcp(
      const std::string& i_serial, uint16_t i_port) = 0;
};

}  // namespace iv::ports
