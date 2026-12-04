#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/engine/Event.h"

namespace iv::logcat {

// The user picks a device.
struct DeviceChosen {
  std::string serial;
};
struct StreamStartPressed {};
struct StreamStopPressed {};
// Try again to reach the devices.
struct DevicesRetryPressed {};
// Freeze the view, while capture goes on, and follow it again.
struct StreamPausePressed {};
struct StreamResumePressed {};

// From the parent: the stream is being asked for, and this is its load.
struct StreamBegan {
  uint64_t run = 0U;
};
// From the parent: files take its place, or nothing does.
struct StreamClosed {};
// From the parent: it is being read again, as new filters make the engine do.
struct StreamReloading {};

// From the engine.
struct DevicesListed {
  DeviceList list;
};
struct StreamReported {
  StreamChanged change;
};
struct StreamCounted {
  uint64_t lineCount = 0U;
};
// What was captured cannot be read.
struct StreamReadFailed {
  base::Error error;
};

using StreamMsg =
    std::variant<DeviceChosen, StreamStartPressed, StreamStopPressed,
                 DevicesRetryPressed, StreamPausePressed, StreamResumePressed,
                 StreamBegan, StreamClosed, StreamReloading, DevicesListed,
                 StreamReported, StreamCounted, StreamReadFailed>;

}  // namespace iv::logcat
