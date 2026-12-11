#pragma once

#include <cstddef>
#include <expected>
#include <filesystem>
#include <span>

#include "iv/base/Error.h"

namespace iv::ports {

// A file being written. It stays after this object is gone, unless nothing was
// written to it.
class TempFile {
 public:
  virtual ~TempFile() = default;

  // What the store calls it: the path of its FileRef.
  virtual const std::filesystem::path& path() const = 0;

  // Adds bytes at the end. A reader opened afterwards sees them. One thread at
  // a time.
  virtual std::expected<void, base::Error> append(
      const std::span<const std::byte> i_bytes) = 0;
};

}  // namespace iv::ports
