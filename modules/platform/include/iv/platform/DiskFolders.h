#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <vector>

#include "iv/base/Error.h"

namespace iv::platform {

// One thing in a folder of the disk.
struct DiskEntry {
  std::filesystem::path name;  // the name alone
  bool folder = false;
  uint64_t size = 0U;  // of a file, in bytes
};

// Folders of the disk, for a tree of them. Not for the web. Any thread may call
// it, and each call waits for the disk.
class DiskFolders {
 public:
  // What is in a folder, in no order. A folder that cannot be read, such as one
  // the user may not enter, is an error.
  static std::expected<std::vector<DiskEntry>, base::Error> list(
      const std::filesystem::path& i_folder);

  // Deletes a folder of caches with all it holds. It does so only if no cache
  // in it is being written, so a window that has one open is never harmed. A
  // link in it is deleted, not what it leads to.
  static std::expected<void, base::Error> removeCaches(
      const std::filesystem::path& i_folder);
};

}  // namespace iv::platform
