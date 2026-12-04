#pragma once

#include "iv/ports/DeviceService.h"
#include "iv/ports/Executor.h"
#include "iv/ports/FileSystem.h"
#include "iv/ports/TempFileStore.h"

namespace iv::logcat {

// Everything the engine needs from the outside world.
struct Ports {
  ports::FileSystem& files;
  ports::Executor& executor;
  // For streaming. Without both of them there is none, and StartStream says so.
  ports::DeviceService* devices = nullptr;
  ports::TempFileStore* captures = nullptr;  // where streams are written
};

}  // namespace iv::logcat
