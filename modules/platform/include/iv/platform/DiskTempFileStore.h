#pragma once

#include <chrono>
#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "iv/base/Error.h"
#include "iv/platform/StdFileSystem.h"
#include "iv/ports/TempFileStore.h"

namespace iv::platform {

// Temporary files on disk, each in the folder and named as TempFileName says.
class DiskTempFileStore final : public ports::TempFileStore {
 public:
  // The folder is made when the first file is. i_prefix is part of every name.
  DiskTempFileStore(std::filesystem::path i_folder, std::string i_prefix);

  std::expected<std::unique_ptr<ports::ByteSource>, base::Error> open(
      const ports::FileRef& i_file) override;
  std::expected<std::unique_ptr<ports::TempFile>, base::Error> create()
      override;
  std::expected<std::vector<ports::StoredFile>, base::Error> list() override;
  // The file and its cache (DiskCacheStore). Another process that has the file
  // open is not noticed on macOS and Linux, where it goes on writing to a file
  // nobody sees. Windows refuses, and the file is then in use.
  std::expected<ports::RemoveOutcome, base::Error> remove(
      const std::filesystem::path& i_path) override;
  // Whether a writer holds the file's lock, in this process or another.
  std::expected<bool, base::Error> isWritten(
      const ports::FileRef& i_file) override;
  // Only files with the names this store gives are deleted, with their caches
  // (DiskCacheStore). Anything else in the folder is left alone.
  std::expected<void, base::Error> removeOlderThan(
      const std::chrono::system_clock::time_point i_limit) override;

 private:
  std::filesystem::path m_folder;
  std::string m_prefix;
  StdFileSystem m_files;  // reads them
};

}  // namespace iv::platform
