#pragma once

#include <cstdint>
#include <string>

namespace iv::terminal {

// What shell to open.
struct ShellRequest {
  std::string serial;
  uint16_t cols = 80U;
  uint16_t rows = 24U;
  // What the news of this shell is told with: the asker's own number.
  uint64_t ticket = 0U;
};

}  // namespace iv::terminal
