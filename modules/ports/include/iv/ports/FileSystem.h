#pragma once

#include <expected>
#include <filesystem>
#include <memory>
#include <string>

#include "iv/base/Error.h"
#include "iv/ports/ByteSource.h"

namespace iv::ports {

class FileSystem {
 public:
  virtual ~FileSystem() = default;

  virtual std::expected<std::unique_ptr<ByteSource>, base::Error> open(
      const std::filesystem::path& i_path) = 0;

  // What tells this version of the file from any other: a string that changes
  // whenever its content may have. Each file system makes it its own way, and
  // a cache is kept for it. It never waits for the file: a file system whose
  // files are still on their way knows their identities before.
  virtual std::expected<std::string, base::Error> identity(
      const std::filesystem::path& i_path) = 0;
};

}  // namespace iv::ports
