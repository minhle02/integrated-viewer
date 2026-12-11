#pragma once

#include <expected>
#include <filesystem>
#include <memory>
#include <string>

#include "iv/ports/FileSystem.h"

namespace iv::platform {

// Portable FileSystem built on the standard library.
class StdFileSystem final : public ports::FileSystem {
 public:
  std::expected<std::unique_ptr<ports::ByteSource>, base::Error> open(
      const ports::FileRef& i_file) override;
  // Its size, its time, and its first and last 1,000 bytes.
  std::expected<std::string, base::Error> identity(
      const ports::FileRef& i_file) override;
};

}  // namespace iv::platform
