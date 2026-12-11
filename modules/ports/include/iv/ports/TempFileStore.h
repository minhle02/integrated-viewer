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

// What became of a file asked to be removed.
enum RemoveOutcome : uint8_t {
  REMOVE_OUTCOME_REMOVED = 0,
  // Someone holds it open, such as another tab: it is left as it is.
  REMOVE_OUTCOME_IN_USE,
  // There was no such file, which is as good as removed.
  REMOVE_OUTCOME_GONE,
};

// A file of a store, as the store lists it.
struct StoredFile {
  std::filesystem::path name;                     // the name alone
  uint64_t size = 0U;                             // in bytes, for now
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

  // Removes one of the store's own files, with what was made of it as it was
  // read, such as its cache. i_path is the file as the store lists it: its
  // folder and its name. A path that is not of the store, a name it does not
  // give, or anything but a plain file, is an error, and nothing is touched.
  virtual std::expected<RemoveOutcome, base::Error> remove(
      const std::filesystem::path& /*i_path*/) {
    return std::unexpected(base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                                       "This store cannot remove files."});
  }

  // Deletes the store's files last written before i_limit.
  virtual std::expected<void, base::Error> removeOlderThan(
      const std::chrono::system_clock::time_point i_limit) = 0;
};

}  // namespace iv::ports
