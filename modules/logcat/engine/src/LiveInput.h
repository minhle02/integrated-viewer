#pragma once

#include <cstdint>
#include <optional>
#include <variant>

#include "iv/base/Error.h"
#include "iv/ports/DeviceService.h"

// What reaches the session from the threads that follow devices. `capture` is
// the number of the capture it is about.

namespace iv::logcat {

// The log of the device is being read.
struct IngestStarted {
  uint64_t capture = 0U;
};

// More has been written to the capture.
struct CaptureGrew {
  uint64_t capture = 0U;
  uint64_t size = 0U;  // of the file now
};

// Nothing more will be written.
struct IngestEnded {
  uint64_t capture = 0U;
  uint64_t size = 0U;                // of the file in the end
  std::optional<base::Error> error;  // why, if it was not asked to stop
};

struct DevicesChanged {
  ports::DeviceSnapshot snapshot;
};

using LiveInput =
    std::variant<IngestStarted, CaptureGrew, IngestEnded, DevicesChanged>;

}  // namespace iv::logcat
