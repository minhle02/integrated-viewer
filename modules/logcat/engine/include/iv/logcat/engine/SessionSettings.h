#pragma once

#include <cstddef>
#include <cstdint>

namespace iv::logcat {

struct SessionSettings {
  size_t blockSize = size_t{1} << 20U;  // bytes read at a time
  // Blocks in memory at once, per load and per search. One more than the
  // workers that parse them: 6 is the most the apps use.
  uint32_t bufferCount = 7U;
};

}  // namespace iv::logcat
