#pragma once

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

  // A Unix socket in the abstract namespace of the device, as a stream. Ask for
  // transport first.
  static std::string localAbstract(const std::string_view i_name);
};

}  // namespace iv::adb
