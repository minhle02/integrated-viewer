#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>

namespace iv::logcat {

struct EngineSettings {
  size_t blockSize = size_t{1} << 20U;  // bytes read at a time
  // Blocks in memory at once, per load and per search. One more than the
  // workers that parse them: 6 is the most the apps use.
  uint32_t bufferCount = 7U;
  // Whether files are read through their caches, where there is a store.
  bool useCache = true;
  // How often the journal of a cache that another engine writes is read.
  std::chrono::milliseconds followPeriod{200};
};

}  // namespace iv::logcat
