#pragma once

#include <chrono>
#include <expected>
#include <filesystem>
#include <memory>
#include <string>

#include "iv/base/Error.h"
#include "iv/platform/StdFileSystem.h"
#include "iv/ports/TempFileStore.h"

namespace iv::platform {

// Temporary files on disk. Each is <folder>/<prefix>-<ns>.log, where <ns> is
// the time it was made, in nanoseconds since 1970, so that the names sort in
// time order.
class DiskTempFileStore final : public ports::TempFileStore {
 public:
  // The folder is made when the first file is. i_prefix is part of every name.
  DiskTempFileStore(std::filesystem::path i_folder, std::string i_prefix);

  std::expected<std::unique_ptr<ports::ByteSource>, base::Error> open(
      const std::filesystem::path& i_path) override;
  std::expected<std::unique_ptr<ports::TempFile>, base::Error> create()
      override;
  // Only files with the names this store gives are deleted. Anything else in
  // the folder is left alone.
  std::expected<void, base::Error> removeOlderThan(
      const std::chrono::system_clock::time_point i_limit) override;

 private:
  // Whether the store could have given a file this name.
  bool isOwnName(const std::string& i_name) const;

  std::filesystem::path m_folder;
  std::string m_prefix;
  StdFileSystem m_files;  // reads them
};

}  // namespace iv::platform
