#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <variant>
#include <vector>

#include "cache/BlockRecord.h"
#include "cache/CacheCheck.h"
#include "cache/CacheWriter.h"
#include "iv/ports/CacheStore.h"

namespace iv::logcat {

// What a file's cache can be now.

// Not looked at yet.
struct CacheUnchecked {};

// All of the file is in it.
struct CacheSealed {};

// Written here, between two writes. The writer holds the lock.
struct CacheIdle {
  std::unique_ptr<CacheWriter> writer;
};

// Written here, and a block is being written: a task has the writer.
struct CacheWriting {};

// Another engine writes it.
struct CacheFollowing {
  std::string identity;              // what the cache is of
  std::vector<BlockRecord> records;  // what has been read of it so far
};

// Not used: the file is read as text.
struct CacheText {};

using CacheStatus = std::variant<CacheUnchecked, CacheSealed, CacheIdle,
                                 CacheWriting, CacheFollowing, CacheText>;

// The cache of one file of a load. Every change of its state is one of these
// methods, and leaving CacheIdle for anything but CacheWriting lets go of the
// writer, and so of its lock.
class FileCache {
 public:
  explicit FileCache(CacheStatus i_status);

  const CacheStatus& status() const { return m_status; }

  // Whether it is written here, now or between two writes.
  bool isBuilding() const;

  // Whether it is written here and a write can start.
  bool isIdle() const;

  // From CacheUnchecked: takes what the check found, with its writer.
  void found(FileCheck& o_check);

  // From CacheIdle: gives the writer, for a write to start.
  std::unique_ptr<CacheWriter> startWrite();

  // From CacheWriting: the block is written, and the cache sealed after it or
  // not. A sealed one has no use for its writer.
  void written(std::unique_ptr<CacheWriter> i_writer, const bool i_sealed);

  // From CacheWriting: the block could not be written, which ends the cache.
  void writeFailed();

  // Marks a cache written here as all there is of the first i_size bytes of the
  // file at i_path. Does nothing for one in any other state.
  void seal(const uint64_t i_size, const std::filesystem::path& i_path);

  // Stops writing a cache between two writes. Does nothing for one not written
  // here.
  void giveUp();

  // A followed cache has more records, or its writer sealed it. Does nothing
  // for one not followed.
  void grew(const std::vector<BlockRecord>& i_records, const bool i_sealed);

  // From CacheFollowing: its writer is gone and i_lock is its lock. Goes on
  // writing it, from the records read, or gives it up.
  void takeOver(std::shared_ptr<ports::WriterLock> i_lock,
                ports::CacheFolder& i_folder,
                const std::filesystem::path& i_path);

 private:
  CacheStatus m_status;
};

}  // namespace iv::logcat
