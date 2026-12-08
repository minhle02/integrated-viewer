#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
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
  // What the cache is of, and what its folder is named by: keyOf the file's
  // identity.
  std::string identity;
};

// Checks the cache of a file, and takes it over if no one writes it. Only its
// journal is read, and the file system is asked only for the file's identity:
// the file is not opened, and is not waited for. It removes the file's caches
// of other identities on the way. A cache that cannot be used is no error: the
// file is then read as text.
//
// A cache that holds all of its file but is not sealed stays resumed: the
// file's size is not known here. Reading it gives the file's end, which seals
// it.
class CacheCheck {
 public:
  static FileCheck run(ports::FileSystem& i_files, ports::CacheStore& i_caches,
                       const std::filesystem::path& i_path);

  // 16 hex digits, a hash of a file system's identity: a safe folder name,
  // whatever the identity holds.
  static std::string keyOf(std::string_view i_identity);
};

}  // namespace iv::logcat
