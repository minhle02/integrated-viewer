#pragma once

#include <chrono>

namespace iv::terminal {

// How long the service waits for what. The tests set short ones.
struct ShellTimes {
  // One read of the shell: how often a stop is looked for.
  std::chrono::milliseconds readPoll{100};
  // A write to the shell.
  std::chrono::milliseconds write{10000};
  // The least time between two sizes sent to the shell.
  std::chrono::milliseconds resizeGap{50};
  // "id -u".
  std::chrono::milliseconds user{3000};
  // For the device to go, and then to come back, after a restart of adbd.
  std::chrono::milliseconds disconnect{5000};
  std::chrono::milliseconds back{15000};
  // A wait for the device is made in slices of this, so that an end of the
  // service is not held up by it.
  std::chrono::milliseconds backSlice{1000};
};

}  // namespace iv::terminal
