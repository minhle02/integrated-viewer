#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <utility>

#include "iv/base/Error.h"
#include "iv/ports/ByteSource.h"

namespace iv::ports {

// What tells one version of a file from another, besides its bytes.
struct FileInfo {
  uint64_t size = 0U;
  // When it was last written, in milliseconds from a start of the platform's
  // own, or 0 where that is not known. It is only compared.
  int64_t modifiedMs = 0;
};

class FileSystem {
 public:
  virtual ~FileSystem() = default;

  virtual std::expected<std::unique_ptr<ByteSource>, base::Error> open(
      const std::filesystem::path& i_path) = 0;

  // The file's size and time. By default the size of what open gives, and no
  // time.
  virtual std::expected<FileInfo, base::Error> info(
      const std::filesystem::path& i_path) {
    auto source = open(i_path);
    if (!source) {
      return std::unexpected(std::move(source.error()));
    }
    return FileInfo{(*source)->size(), 0};
  }
};

}  // namespace iv::ports
