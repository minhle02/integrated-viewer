#pragma once

#include <chrono>
#include <expected>
#include <filesystem>
#include <memory>
#include <string>

#include "iv/base/Error.h"
#include "iv/base/PathText.h"
#include "iv/ports/FileSystem.h"
#include "iv/ports/TempFile.h"

namespace iv::ports {

// The temporary files of one folder. open() reads any of them, also one still
// being written. Any thread may call it.
class TempFileStore : public FileSystem {
 public:
  // A file's name, which no other file of the store has had: its size and time
  // change while it is written, so they cannot tell it apart.
  std::expected<std::string, base::Error> identity(
      const std::filesystem::path& i_path) override {
    return base::PathText::utf8(i_path.filename());
  }

  // A new, empty file, named after the time it is made.
  virtual std::expected<std::unique_ptr<TempFile>, base::Error> create() = 0;

  // Deletes the store's files last written before i_limit.
  virtual std::expected<void, base::Error> removeOlderThan(
      const std::chrono::system_clock::time_point i_limit) = 0;
};

}  // namespace iv::ports
