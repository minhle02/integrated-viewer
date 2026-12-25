#pragma once

#include <cstdint>
#include <memory>
#include <variant>
#include <vector>

#include "cache/BlockRecord.h"
#include "cache/WatchedCache.h"
#include "iv/ports/CacheStore.h"
#include "iv/ports/GrowingFiles.h"

// What reaches the session about what others write: the growth of a capture,
// and the caches that other engines write.

namespace iv::logcat {

// The file followed goes further now, or has ended. `follow` is the number of
// the follow it is of.
struct FileGrew {
  uint64_t follow = 0U;
  ports::FileExtent extent;
};

// What a JournalTask finds of a cache that another engine writes. `run` is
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

using JournalNews = std::variant<JournalGrew, WriterGone>;

// The timer of a run's JournalWatcher fired: it is time to look again.
struct JournalPeriod {
  uint64_t run = 0U;
};

// The one result of a JournalTask: the caches to go on watching, back from
// lease, and what it found, in order.
struct JournalLooked {
  uint64_t run = 0U;
  std::vector<WatchedCache> watched;
  std::vector<JournalNews> news;
};

using LiveInput = std::variant<FileGrew, JournalPeriod, JournalLooked>;

}  // namespace iv::logcat
