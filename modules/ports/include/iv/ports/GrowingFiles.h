#pragma once

#include <cstdint>
#include <optional>

#include "iv/ports/FileRef.h"

namespace iv::ports {

// How far a file that is being written goes.
struct FileExtent {
  uint64_t size = 0U;  // bytes that may be read
  bool ended = false;  // no more will come
};

// Is told how a file goes on growing.
class GrowthListener {
 public:
  virtual ~GrowthListener() = default;

  // Called on any thread. It must return soon, and not call GrowingFiles.
  virtual void grew(const FileExtent& i_extent) = 0;
};

// Which files are still being written. A file followed is read through a
// FileSystem, as any other. Any thread may call it.
class GrowingFiles {
 public:
  virtual ~GrowingFiles() = default;

  // The extent of a new file, one being written or just written, the first time
  // it is asked for; i_listener is told how it goes on. Nothing for any other
  // file, and for a later ask: a load that follows a file writes its cache
  // from the first line, so the file must have none yet.
  virtual std::optional<FileExtent> follow(const FileRef& i_file,
                                           GrowthListener& i_listener) = 0;

  // The listener is not called after this returns.
  virtual void unfollow(GrowthListener& i_listener) = 0;
};

}  // namespace iv::ports
