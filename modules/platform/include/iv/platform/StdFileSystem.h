#pragma once

#include <expected>
#include <filesystem>
#include <memory>

#include "iv/ports/FileSystem.h"

namespace iv::platform {

// Portable FileSystem built on the standard library.
class StdFileSystem final : public ports::FileSystem {
 public:
  std::expected<std::unique_ptr<ports::ByteSource>, base::Error> open(
      const std::filesystem::path& i_path) override;
  std::expected<ports::FileInfo, base::Error> info(
      const std::filesystem::path& i_path) override;
};

}  // namespace iv::platform
