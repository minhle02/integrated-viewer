#pragma once

#include <cstdint>

namespace iv::ports {

// The user that the device's adb daemon runs as.
enum AdbdUser : uint8_t {
  ADBD_USER_ROOT = 0,
  ADBD_USER_SHELL,
  ADBD_USER_MAX,
};

}  // namespace iv::ports
