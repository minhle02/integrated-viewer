#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <vector>

#include "iv/base/Error.h"
#include "iv/ports/FileSystem.h"
#include "iv/ports/TempFileStore.h"

namespace iv::platform {

// Puts the content of files into one new file of a temporary store: what a
// browser does where it cannot write a file the user names, and starts a
// download of the new one. It waits for what it reads and writes, so a
// browser's main thread must not call it.
class ConcatToTemp {
 public:
  struct Result {
    std::filesystem::path
        path;  // of the new file, as the target's open() takes it
    uint64_t bytes = 0U;
  };

  // The sources are read one after the other, in the order given, each as far
  // as it goes when it is opened: one that grows is copied to the end it had
  // then. The new file is closed when this returns, and stays. If it fails, the
  // new file is removed again.
  static std::expected<Result, base::Error> run(
      ports::FileSystem& o_files,
      const std::vector<std::filesystem::path>& i_sources,
      ports::TempFileStore& o_target);
};

}  // namespace iv::platform
