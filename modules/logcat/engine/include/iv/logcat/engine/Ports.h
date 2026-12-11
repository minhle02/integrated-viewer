#pragma once

#include "iv/ports/CacheStore.h"
#include "iv/ports/Executor.h"
#include "iv/ports/FileSystem.h"
#include "iv/ports/GrowingFiles.h"

namespace iv::logcat {

// Everything the engine needs from the outside world.
struct Ports {
  ports::FileSystem& files;
  ports::Executor& executor;
  // Which files are still being written. A file it knows, opened alone, is
  // followed as it grows. Without it every file is read as it is.
  ports::GrowingFiles* growing = nullptr;
  // Where caches are kept. Without it every file is read as text.
  ports::CacheStore* caches = nullptr;
};

}  // namespace iv::logcat
