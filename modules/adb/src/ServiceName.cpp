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

std::string ServiceName::localAbstract(const std::string_view i_name) {
  return "localabstract:" + std::string(i_name);
}

}  // namespace iv::adb
