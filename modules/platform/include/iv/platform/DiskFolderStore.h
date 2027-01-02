#pragma once

#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "iv/base/Error.h"
#include "iv/platform/StdFileSystem.h"
#include "iv/ports/FolderStore.h"

namespace iv::platform {

// Folders under a folder of the disk. Not for the web.
class DiskFolderStore final : public ports::FolderStore {
 public:
  // The root is made when the first folder is.
  explicit DiskFolderStore(std::filesystem::path i_root);

  std::expected<std::unique_ptr<ports::ByteSource>, base::Error> open(
      const ports::FileRef& i_file) override;
  std::expected<std::string, base::Error> identity(
      const ports::FileRef& i_file) override;
  std::expected<bool, base::Error> makeFolder(
      const std::filesystem::path& i_folder) override;
  std::expected<std::vector<std::filesystem::path>, base::Error> folders(
      const std::filesystem::path& i_folder) override;
  std::expected<std::vector<std::filesystem::path>, base::Error> files(
      const std::filesystem::path& i_folder) override;
  // On Windows, a folder with an open file is in use. Other systems remove it,
  // and who has the file open reads on.
  std::expected<ports::RemoveOutcome, base::Error> removeFolder(
      const std::filesystem::path& i_folder) override;

 private:
  // The names of what is of this type in a folder.
  std::expected<std::vector<std::filesystem::path>, base::Error> names(
      const std::filesystem::path& i_folder,
      std::filesystem::file_type i_type) const;

  std::filesystem::path m_root;
  StdFileSystem m_files;
};

}  // namespace iv::platform
