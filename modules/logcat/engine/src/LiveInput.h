#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

#include "cache/BlockRecord.h"
#include "iv/base/Error.h"
#include "iv/ports/CacheStore.h"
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

// What JournalWatcher finds of a cache that another engine writes. `run` is
// the load it is for, and `file` the file's place in it.
//
// The journal has more records, or was sealed.
struct JournalGrew {
  uint64_t run = 0U;
  uint32_t file = 0U;
  std::vector<BlockRecord> records;  // the new ones, in order
  bool sealed = false;
};

// The engine that wrote the cache is gone, and left it unsealed. The lock it
// held is taken now, for this run to go on with the cache.
struct WriterGone {
  uint64_t run = 0U;
  uint32_t file = 0U;
  std::shared_ptr<ports::WriterLock> lock;
};

using LiveInput = std::variant<IngestStarted, CaptureGrew, IngestEnded,
                               DevicesChanged, JournalGrew, WriterGone>;

}  // namespace iv::logcat
