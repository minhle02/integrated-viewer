#include "iv/adb/ServiceName.h"

namespace iv::adb {

std::string ServiceName::trackDevices() { return "host:track-devices"; }

std::string ServiceName::transport(const std::string_view i_serial) {
  return "host:transport:" + std::string(i_serial);
}

std::string ServiceName::logcat() { return "exec:logcat -v threadtime -T 1"; }

}  // namespace iv::adb
