#pragma once

#include <chrono>

namespace iv::platform {

// How long the page's host may take. A read has a time limit of its own.
struct BrowserTimes {
  std::chrono::milliseconds open{15000};   // to open a connection
  std::chrono::milliseconds write{10000};  // to take what is written
};

}  // namespace iv::platform
