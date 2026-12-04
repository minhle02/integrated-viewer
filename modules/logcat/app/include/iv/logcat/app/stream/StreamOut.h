#pragma once

#include <string>
#include <variant>

// What the stream feature asks of its parent.

namespace iv::logcat {

// Show this device's log in place of what is open, and send StreamBegan.
struct StreamStartWanted {
  std::string serial;
};
struct StreamStopWanted {};
struct DevicesRetryWanted {};
// Follow the newest line of the log, or stop doing so.
struct StreamFollowWanted {
  bool following = false;
};

using StreamOut = std::variant<StreamStartWanted, StreamStopWanted,
                               DevicesRetryWanted, StreamFollowWanted>;

}  // namespace iv::logcat
