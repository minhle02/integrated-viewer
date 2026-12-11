#pragma once

#include <cstdint>
#include <memory>
#include <variant>
#include <vector>

#include "cache/BlockRecord.h"
#include "iv/ports/CacheStore.h"
#include "iv/ports/GrowingFiles.h"

// What reaches the session from the threads that follow what is written by
// others.

namespace iv::logcat {

// The file followed goes further now, or has ended. `follow` is the number of
// the follow it is of.
struct FileGrew {
  uint64_t follow = 0U;
  ports::FileExtent extent;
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

using LiveInput = std::variant<FileGrew, JournalGrew, WriterGone>;

}  // namespace iv::logcat
