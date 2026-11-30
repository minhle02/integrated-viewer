#pragma once

#include "iv/ports/Executor.h"
#include "iv/ports/FileSystem.h"

namespace iv::logcat {

// Everything the engine needs from the outside world. SpoolStore and
// DeviceService are added with the features that use them.
struct Ports {
  ports::FileSystem& files;
  ports::Executor& executor;
};

}  // namespace iv::logcat
