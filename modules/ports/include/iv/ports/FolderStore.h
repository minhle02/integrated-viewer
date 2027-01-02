#pragma once

#include <expected>
#include <filesystem>
#include <vector>

#include "iv/base/Error.h"
#include "iv/ports/FileSystem.h"
#include "iv/ports/TempFileStore.h"

namespace iv::ports {

// Folders under one root, whose files others write, such as the helpers of the
// plugins. open() and identity() take a file under the root, by its whole path.
// The other calls take a folder by its path from the root, with no "..". Any
// thread may call it, but not the browser's main thread: the calls wait.
class FolderStore : public FileSystem {
 public:
  // Makes a folder, and those above it. False: it was there already.
  virtual std::expected<bool, base::Error> makeFolder(
      const std::filesystem::path& i_folder) = 0;

  // The names of the folders in a folder, in no order. Empty: the root. A
  // folder that is not there has none.
  virtual std::expected<std::vector<std::filesystem::path>, base::Error>
  folders(const std::filesystem::path& i_folder) = 0;

  // The same for the files in a folder.
  virtual std::expected<std::vector<std::filesystem::path>, base::Error> files(
      const std::filesystem::path& i_folder) = 0;

  // Removes a folder with all that is in it.
  virtual std::expected<RemoveOutcome, base::Error> removeFolder(
      const std::filesystem::path& i_folder) = 0;
};

}  // namespace iv::ports
