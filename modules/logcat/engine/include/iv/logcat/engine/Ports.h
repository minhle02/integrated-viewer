#pragma once

#include "iv/ports/FileSystem.h"

namespace iv::logcat {

// Everything the engine needs from the outside world. SpoolStore,
// DeviceService and Executor are added with the features that use them.
struct Ports {
  ports::FileSystem& files;
};

}  // namespace iv::logcat
