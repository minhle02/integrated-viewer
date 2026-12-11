#pragma once

#include <string>
#include <variant>

#include "iv/ports/FileRef.h"

// What the stream feature asks of its parent.

namespace iv::logcat {

// Show this device's log in place of what is open, and send StreamBegan.
// Then ask for the stream.
struct StreamStartWanted {
  std::string serial;
};
struct StreamStopWanted {};
// Load the file the stream is written to, which is made now.
struct StreamLoadWanted {
  ports::FileRef file;
};
struct DevicesRetryWanted {};
// Follow the newest line of the log, or stop doing so.
struct StreamFollowWanted {
  bool following = false;
};

using StreamOut =
    std::variant<StreamStartWanted, StreamStopWanted, StreamLoadWanted,
                 DevicesRetryWanted, StreamFollowWanted>;

}  // namespace iv::logcat
