#pragma once

#include <cstddef>
#include <cstdint>

namespace iv::logcat {

struct SessionSettings {
  size_t blockSize = size_t{4} << 20U;  // bytes read at a time
  uint32_t bufferCount = 5U;            // blocks in memory at once, per load
};

}  // namespace iv::logcat
