#pragma once

#include <chrono>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "iv/base/Error.h"
#include "iv/base/PathText.h"
#include "iv/ports/FileSystem.h"
#include "iv/ports/TempFile.h"

namespace iv::ports {

// A file of a store, as the store lists it.
struct StoredFile {
  std::filesystem::path name;  // the name alone
  uint64_t size = 0U;          // in bytes, for now
  std::chrono::system_clock::time_point written;  // when it last changed
};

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

  // The store's own files, in no order: only those with names it gives. A
  // folder not made yet has none. A store that cannot say gives an error.
  virtual std::expected<std::vector<StoredFile>, base::Error> list() {
    return std::unexpected(base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                                       "This store cannot list its files."});
  }

  // Deletes the store's files last written before i_limit.
  virtual std::expected<void, base::Error> removeOlderThan(
      const std::chrono::system_clock::time_point i_limit) = 0;
};

}  // namespace iv::ports
