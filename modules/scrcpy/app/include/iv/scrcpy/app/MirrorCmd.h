#pragma once

#include <cstdint>
#include <string>
#include <variant>

#include "iv/scrcpy/api/MirrorRequest.h"
#include "iv/scrcpy/core/ControlMessage.h"

namespace iv::scrcpy {

// What the app asks of the world, as data.
struct StartMirror {
  MirrorRequest request;
};
struct StopMirror {};
struct SendControl {
  ControlMessage message;
};
struct ListDisplays {
  std::string serial;
  uint64_t ticket = 0U;
};
// Try again to reach the devices.
struct RetryDevices {};

using MirrorCmd = std::variant<StartMirror, StopMirror, SendControl,
                               ListDisplays, RetryDevices>;

}  // namespace iv::scrcpy
