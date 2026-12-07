#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "cache/BlockRecord.h"
#include "cache/CacheWriter.h"
#include "cache/Journal.h"
#include "iv/logcat/api/Event.h"
#include "iv/ports/CacheStore.h"
#include "iv/ports/FileSystem.h"

namespace iv::logcat {

// What was found of one file's cache, and what it takes to read the file.
struct FileCheck {
  CacheState state = CACHE_STATE_TEXT;
  std::shared_ptr<ports::CacheFolder> folder;  // unless the state is text
  // The good blocks of the cache, in order: all of them for a sealed cache,
  // those to go on from for one resumed or followed.
  std::vector<BlockRecord> records;
  // For one followed: what has been read of its journal, to go on from.
  JournalRead journal;
  // For one built or resumed: its writer, which holds the lock.
  std::unique_ptr<CacheWriter> writer;
  uint64_t fileSize = 0U;
  std::string identity;
};

// Checks the cache of a file, and takes it over if no one writes it: only its
// journal is read, and the first and last bytes of the file. It removes the
// file's caches of other identities on the way. A cache that cannot be used
// is no error: the file is then read as text.
class CacheCheck {
 public:
  static FileCheck run(ports::FileSystem& i_files, ports::CacheStore& i_caches,
                       const std::filesystem::path& i_path);
};

}  // namespace iv::logcat
