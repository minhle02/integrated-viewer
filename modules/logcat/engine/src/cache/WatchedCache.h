#pragma once

#include <cstdint>
#include <memory>

#include "cache/Journal.h"
#include "iv/ports/CacheStore.h"

namespace iv::logcat {

// A cache that another engine writes, followed from what has been read of its
// journal. `file` is the file's place in its run.
struct WatchedCache {
  uint32_t file = 0U;
  std::shared_ptr<ports::CacheFolder> folder;
  JournalRead read;
};

}  // namespace iv::logcat
