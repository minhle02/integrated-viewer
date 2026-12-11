#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <string>

namespace iv::logcat {

// The choosers of a system that has folders and named files. A browser has
// neither, and gives none.
class FileDialogs {
 public:
  // None if the choice was given up.
  using FolderDone = std::function<void(std::optional<std::filesystem::path>)>;
  using FileNamed = std::function<void(std::optional<std::filesystem::path>)>;

  virtual ~FileDialogs() = default;

  // Lets the user choose a folder, without waiting for the choice. i_done is
  // called once, on the UI thread.
  virtual void chooseFolder(FolderDone i_done) = 0;

  // Lets the user name a file to write, which starts as i_suggestedName,
  // without waiting. i_done is called once, on the UI thread.
  virtual void chooseSaveFile(const std::string& i_suggestedName,
                              FileNamed i_done) = 0;
};

}  // namespace iv::logcat
