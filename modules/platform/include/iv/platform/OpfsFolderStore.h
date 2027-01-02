#pragma once

#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "iv/base/Error.h"
#include "iv/platform/OpfsTempFileStore.h"
#include "iv/ports/FolderStore.h"

namespace iv::platform {

// Folders under a folder of the origin's private file system (OPFS), whose
// files Workers write. Web only. A file must be closed before it is opened
// here.
class OpfsFolderStore final : public ports::FolderStore {
 public:
  // i_root is a folder at the root of OPFS, made when the first folder is. The
  // work is done on the thread of i_worker, which must outlive this object and
  // what it opens: a thread of its own would be one more Worker of the page.
  OpfsFolderStore(std::string i_root, OpfsTempFileStore& i_worker);

  std::expected<std::unique_ptr<ports::ByteSource>, base::Error> open(
      const ports::FileRef& i_file) override;
  // The folder, the size and the time of the last change.
  std::expected<std::string, base::Error> identity(
      const ports::FileRef& i_file) override;
  std::expected<bool, base::Error> makeFolder(
      const std::filesystem::path& i_folder) override;
  std::expected<std::vector<std::filesystem::path>, base::Error> folders(
      const std::filesystem::path& i_folder) override;
  std::expected<std::vector<std::filesystem::path>, base::Error> files(
      const std::filesystem::path& i_folder) override;
  // A folder with a file that a Worker holds open is in use.
  std::expected<ports::RemoveOutcome, base::Error> removeFolder(
      const std::filesystem::path& i_folder) override;

 private:
  // Whether the file is in a folder under the root.
  bool isUnder(const std::filesystem::path& i_path) const;

  std::string m_root;
  OpfsTempFileStore::Worker m_worker;
};

}  // namespace iv::platform
