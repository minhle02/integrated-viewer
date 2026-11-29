#pragma once

#include <expected>
#include <filesystem>
#include <memory>

#include "iv/base/Error.h"
#include "iv/ports/ByteSource.h"

namespace iv::ports {

class FileSystem {
 public:
  virtual ~FileSystem() = default;

  virtual std::expected<std::unique_ptr<ByteSource>, base::Error> open(
      const std::filesystem::path& i_path) = 0;
};

}  // namespace iv::ports
