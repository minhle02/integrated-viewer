#pragma once

#include <chrono>

namespace iv::device {

struct AdbTimes {
  // Before the server is tried again after it was lost: this, then twice as
  // long each time, up to the longest.
  std::chrono::milliseconds firstPause{500};
  std::chrono::milliseconds longestPause{8000};
  // How long the server may take to answer a request.
  std::chrono::milliseconds reply{10000};
  // How long the program that starts the server may run.
  std::chrono::milliseconds serverStart{15000};
};

}  // namespace iv::device
