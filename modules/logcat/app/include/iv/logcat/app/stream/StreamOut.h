#pragma once

#include <optional>
#include <string>
#include <variant>

#include "iv/base/Error.h"
#include "iv/ports/FileRef.h"

// What the stream feature asks of its parent.

namespace iv::logcat {

// Show this device's log in place of what is open, and send StreamBegan.
// Then ask for the stream.
struct StreamStartWanted {
  std::string serial;
  std::optional<ports::FileRef> join;  // a capture to join, if any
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

// The join cannot stream, as its device is not ready: show its capture as a
// file instead.
struct StreamJoinDropped {
  ports::FileRef file;
  base::Error why;
};

using StreamOut =
    std::variant<StreamStartWanted, StreamStopWanted, StreamLoadWanted,
                 DevicesRetryWanted, StreamFollowWanted, StreamJoinDropped>;

}  // namespace iv::logcat
