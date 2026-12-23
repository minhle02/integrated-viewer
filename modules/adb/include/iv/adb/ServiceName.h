#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace iv::adb {

// The names of the server's services that are used.
class ServiceName {
 public:
  // The list of devices, and again whenever it changes.
  static std::string trackDevices();

  // Connects what follows on the stream to one device.
  static std::string transport(const std::string_view i_serial);

  // The device's log from its newest line on, as written by logcat, with no
  // terminal to change the line endings. Ask for transport first.
  static std::string logcat();

  // The file transfer service. Ask for transport first.
  static std::string sync();

  // Runs i_command in the device's shell, and gives what it writes. Ask for
  // transport first.
  static std::string shell(const std::string_view i_command);

  // The shell of protocol 2 on a pty, with no command: an interactive shell.
  // i_term is the value of TERM. Ask for transport first.
  static std::string shellPty(const std::string_view i_term);

  // Runs i_command with shell protocol 2 and no pty: stdout, stderr and the
  // exit code come in packets apart. Ask for transport first.
  static std::string shellRaw(const std::string_view i_command);

  // The features of one device, as a comma-separated list, such as
  // "shell_v2,cmd". It needs no transport.
  static std::string features(const std::string_view i_serial);

  // Restarts the device's adb daemon as root, or as the shell user. Ask for
  // transport first. The answer is a line of text.
  static std::string root();
  static std::string unroot();

  // Answer OKAY at once, then a second OKAY when the device goes away, or is
  // there. They need no transport.
  static std::string waitForDisconnect(const std::string_view i_serial);
  static std::string waitForDevice(const std::string_view i_serial);

  // A Unix socket in the abstract namespace of the device, as a stream. Ask for
  // transport first.
  static std::string localAbstract(const std::string_view i_name);

  // A TCP port of the device, on its own side, as a stream. Ask for transport
  // first.
  static std::string tcp(const uint16_t i_port);
};

}  // namespace iv::adb
