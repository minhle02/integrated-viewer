#pragma once

#include "iv/ports/CacheStore.h"
#include "iv/ports/CaptureStore.h"
#include "iv/ports/DeviceService.h"
#include "iv/ports/Executor.h"
#include "iv/ports/FileSystem.h"

namespace iv::logcat {

// Everything the engine needs from the outside world.
struct Ports {
  ports::FileSystem& files;
  ports::Executor& executor;
  // For streaming. Without both of them there is none, and StartStream says so.
  // What captures makes, files opens, as the files of the CAPTURES volume.
  ports::DeviceService* devices = nullptr;
  ports::CaptureStore* captures = nullptr;  // where streams are written
  // Where caches are kept. Without it every file is read as text.
  ports::CacheStore* caches = nullptr;
};

}  // namespace iv::logcat
