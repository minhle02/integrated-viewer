#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

#include "iv/base/Error.h"

// What a volume says of its folders and files.

namespace iv::logcat {

// One thing in a folder, as its volume lists it.
struct ExplorerEntry {
  std::filesystem::path name;  // the name alone, not the path
  bool folder = false;
  uint64_t size = 0U;  // of a file, in bytes
};

// What a volume says of a folder.
struct FolderListing {
  std::vector<ExplorerEntry> entries;
};

// What a volume says of captures it was asked to delete.
struct CaptureDeleteResult {
  std::vector<std::filesystem::path> removed;  // gone, also those already gone
  uint32_t kept = 0U;                // left because someone holds them open
  std::optional<base::Error> error;  // the first thing that went wrong
};

}  // namespace iv::logcat
