#pragma once

#include <chrono>

namespace iv::scrcpy {

struct MirrorTimes {
  // How often a connection to the server's socket is tried, and for how long
  // in all, while the server starts.
  std::chrono::milliseconds retryPause{100};
  std::chrono::milliseconds connectLimit{10000};
  // How long the displays may take to be listed.
  std::chrono::milliseconds listLimit{10000};
  // How long a write to the control channel may take.
  std::chrono::milliseconds controlWrite{1000};
  // How long the app waits for the text that a server that has ended wrote.
  std::chrono::milliseconds logGrace{300};
  // How long a shell command of a plugin may run.
  std::chrono::milliseconds shellLimit{30000};
  // How long a write of a plugin's stream may take, before the stream fails.
  std::chrono::milliseconds streamWrite{5000};
  // How long the device may take for a copy: to take a piece of the file, or
  // to answer after the last one.
  std::chrono::milliseconds copyLimit{30000};
  // How long the adb server may take to open a stream of a plugin.
  std::chrono::milliseconds reply{10000};
};

}  // namespace iv::scrcpy
