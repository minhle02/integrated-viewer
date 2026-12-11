#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string_view>

#include "iv/base/Error.h"
#include "iv/ports/ByteSource.h"
#include "iv/ports/FileRef.h"

namespace iv::ports {

// The files of one cache, besides its lock.
enum CacheFile : uint8_t {
  CACHE_FILE_JOURNAL = 0,  // a record per block, then a sealed record
  CACHE_FILE_PACK,         // the blocks' frames, one after another
  CACHE_FILE_MAX,
};

// The right to write a cache, held while this object lives. It is the
// operating system's lock, so it also ends when its process does.
class WriterLock {
 public:
  virtual ~WriterLock() = default;
};

// A cache file being written, only ever at its end. One thread at a time.
class AppendFile {
 public:
  virtual ~AppendFile() = default;

  virtual uint64_t size() const = 0;

  // Adds bytes at the end. A reader opened afterwards sees them.
  virtual std::expected<void, base::Error> append(
      std::span<const std::byte> i_bytes) = 0;
};

// The folder of one cache: one source, as it was when its identity was taken.
// Any thread may call it.
class CacheFolder {
 public:
  virtual ~CacheFolder() = default;

  // The writer lock, or nothing if another holds it, in this process or in
  // another.
  virtual std::unique_ptr<WriterLock> tryLock() = 0;

  // The file as it is now. A file not written yet reads as empty.
  virtual std::expected<std::unique_ptr<ByteSource>, base::Error> read(
      CacheFile i_file) = 0;

  // Opens the file to append to it, first cut to i_keepBytes if it is longer,
  // which drops the torn end a writer that died left. Only the holder of the
  // writer lock may call it.
  virtual std::expected<std::unique_ptr<AppendFile>, base::Error> append(
      CacheFile i_file, uint64_t i_keepBytes) = 0;
};

// Where caches are kept. Any thread may call it.
class CacheStore {
 public:
  virtual ~CacheStore() = default;

  // The folder of the source's cache of this identity, made if there is none.
  // Nothing where caches cannot be kept, such as a folder that cannot be
  // written: the source is then read as text, which is no error.
  virtual std::unique_ptr<CacheFolder> open(const FileRef& i_source,
                                            std::string_view i_identity) = 0;

  // Removes the source's caches of other identities: those of the file before
  // it changed. One whose writer lock is held is left. A store that cannot tell
  // them from another file's caches leaves them all.
  virtual void removeOthers(const FileRef& i_source,
                            std::string_view i_identity) = 0;
};

}  // namespace iv::ports
