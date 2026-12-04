#pragma once

#include <chrono>
#include <expected>
#include <memory>

#include "iv/base/Error.h"
#include "iv/ports/FileSystem.h"
#include "iv/ports/TempFile.h"

namespace iv::ports {

// The temporary files of one folder. open() reads any of them, also one still
// being written. Any thread may call it.
class TempFileStore : public FileSystem {
 public:
  // A new, empty file, named after the time it is made.
  virtual std::expected<std::unique_ptr<TempFile>, base::Error> create() = 0;

  // Deletes the store's files last written before i_limit.
  virtual std::expected<void, base::Error> removeOlderThan(
      const std::chrono::system_clock::time_point i_limit) = 0;
};

}  // namespace iv::ports
