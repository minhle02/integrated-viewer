#include "iv/adb/ServiceName.h"

namespace iv::adb {

std::string ServiceName::trackDevices() { return "host:track-devices"; }

std::string ServiceName::transport(const std::string_view i_serial) {
  return "host:transport:" + std::string(i_serial);
}

std::string ServiceName::logcat() { return "exec:logcat -v threadtime -T 1"; }

std::string ServiceName::sync() { return "sync:"; }

std::string ServiceName::shell(const std::string_view i_command) {
  return "shell:" + std::string(i_command);
}

std::string ServiceName::shellPty(const std::string_view i_term) {
  return "shell,v2,TERM=" + std::string(i_term) + ",pty:";
}

std::string ServiceName::shellRaw(const std::string_view i_command) {
  return "shell,v2,raw:" + std::string(i_command);
}

std::string ServiceName::features(const std::string_view i_serial) {
  return "host-serial:" + std::string(i_serial) + ":features";
}

std::string ServiceName::root() { return "root:"; }

std::string ServiceName::unroot() { return "unroot:"; }

std::string ServiceName::waitForDisconnect(const std::string_view i_serial) {
  return "host-serial:" + std::string(i_serial) + ":wait-for-any-disconnect";
}

std::string ServiceName::waitForDevice(const std::string_view i_serial) {
  return "host-serial:" + std::string(i_serial) + ":wait-for-any-device";
}

std::string ServiceName::localAbstract(const std::string_view i_name) {
  return "localabstract:" + std::string(i_name);
}

std::string ServiceName::tcp(const uint16_t i_port) {
  return "tcp:" + std::to_string(i_port);
}

}  // namespace iv::adb
