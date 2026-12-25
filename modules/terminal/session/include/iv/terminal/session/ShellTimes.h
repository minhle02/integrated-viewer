#pragma once

#include <chrono>

namespace iv::terminal {

// How long the shell waits for what. The tests set short ones.
struct ShellTimes {
  // For the adb server, until the shell is open.
  std::chrono::milliseconds reply{10000};
  // The least time between two sizes sent to the shell.
  std::chrono::milliseconds resizeGap{50};
  // "id -u".
  std::chrono::milliseconds user{3000};
  // For the daemon's answer to a restart.
  std::chrono::milliseconds answer{30000};
  // For the device to go, and then to come back, after a restart of adbd.
  std::chrono::milliseconds disconnect{5000};
  std::chrono::milliseconds back{15000};
};

}  // namespace iv::terminal
