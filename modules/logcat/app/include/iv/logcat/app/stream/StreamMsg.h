#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/api/Streamer.h"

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

// From the parent: stream from this device, joining a capture of another window
// (see StartStream), as soon as the device is ready.
struct StreamJoinWanted {
  std::string serial;
  ports::FileRef file;
};

// From the parent: the stream is being asked for, with the next ticket.
struct StreamBegan {};
// From the parent: files take its place, or nothing does.
struct StreamClosed {};

// From the streamer.
struct DevicesListed {
  DeviceList list;
};
struct StreamReported {
  StreamChanged change;
};
// From the engine.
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
                 StreamJoinWanted, StreamBegan, StreamClosed, DevicesListed,
                 StreamReported, StreamCounted, StreamReadFailed>;

}  // namespace iv::logcat
