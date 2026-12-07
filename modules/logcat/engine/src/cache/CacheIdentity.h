#pragma once

#include <expected>
#include <filesystem>
#include <string>

#include "iv/base/Error.h"
#include "iv/ports/FileSystem.h"

namespace iv::logcat {

// What a cache is of: a source as it is now. Its cache folder is named by it,
// so a source that changed gets a cache of its own.
class CacheIdentity {
 public:
  // 16 hex digits, a hash of the file's size, its time, and its first and last
  // 1,000 bytes. Reads only those.
  static std::expected<std::string, base::Error> of(
      ports::FileSystem& i_files, const std::filesystem::path& i_path);

  // A capture's identity is its file name: its size and time change while it
  // is written.
  static std::string ofCapture(const std::filesystem::path& i_path);
};

}  // namespace iv::logcat
