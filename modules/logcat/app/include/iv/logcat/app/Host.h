#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/app/explorer/ExplorerState.h"

namespace iv::logcat {

// What the app needs from the system it runs on. Each app implements it.
class Host {
 public:
  using FilesDone = std::function<void(std::vector<std::filesystem::path>)>;

  // None if the choice was given up.
  using FolderDone = std::function<void(std::optional<std::filesystem::path>)>;
  using ListDone =
      std::function<void(std::expected<FolderListing, base::Error>)>;
  using DeleteDone = std::function<void(std::optional<base::Error>)>;
  using CapturesDone = std::function<void(CaptureDeleteResult)>;
  // None if the choice was given up.
  using FileNamed = std::function<void(std::optional<std::filesystem::path>)>;
  // The bytes written, or why not.
  using Saved = std::function<void(std::expected<uint64_t, base::Error>)>;

  virtual ~Host() = default;

  // Lets the user choose files, without waiting for the choice. i_done is
  // called once, on the UI thread, with none if the choice was given up.
  virtual void chooseFiles(FilesDone i_done) = 0;

  // Whether the user can open any folder of the system. A browser cannot.
  virtual bool canOpenFolders() const { return false; }

  // Lets the user choose a folder, without waiting for the choice. i_done is
  // called once, on the UI thread, with none if the choice was given up.
  virtual void chooseFolder(FolderDone i_done) { i_done(std::nullopt); }

  // Lists a folder without waiting. i_done is called once, on the UI thread.
  virtual void listFolder(const std::filesystem::path& /*i_folder*/,
                          ListDone i_done) {
    i_done(std::unexpected(base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                                       "Folders cannot be browsed here."}));
  }

  // Deletes a folder of caches with all it holds, without waiting. A host
  // deletes nothing that is not named as one, and nothing a window is using.
  // i_done is called once, on the UI thread, with why it could not, if so.
  virtual void deleteFolder(const std::filesystem::path& /*i_folder*/,
                            DeleteDone i_done) {
    i_done(base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                       "Folders cannot be deleted here."});
  }

  // Deletes captures of earlier streams with their caches, without waiting. A
  // host deletes only files of its own capture folder, and leaves those that
  // are held open. i_done is called once, on the UI thread.
  virtual void deleteCaptures(const std::vector<std::filesystem::path>& i_paths,
                              CapturesDone i_done) {
    CaptureDeleteResult result;
    result.kept = static_cast<uint32_t>(i_paths.size());
    result.error = base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                               "Captures cannot be deleted here."};
    i_done(std::move(result));
  }

  // Whether the user can save a log to a file of the system. A browser cannot.
  virtual bool canSave() const { return false; }

  // Lets the user name a file to write, which starts as i_suggestedName,
  // without waiting. i_done is called once, on the UI thread, with none if the
  // choice was given up.
  virtual void chooseSaveFile(const std::string& /*i_suggestedName*/,
                              FileNamed i_done) {
    i_done(std::nullopt);
  }

  // Writes the content of the files, one after the other, to the file
  // i_destination, without waiting. i_done is called once, on the UI thread.
  virtual void saveFiles(const std::vector<std::filesystem::path>& /*i_sources*/,
                         const std::filesystem::path& /*i_destination*/,
                         Saved i_done) {
    i_done(std::unexpected(base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                                       "Logs cannot be saved here."}));
  }

  // Puts text, in UTF-8, on the clipboard.
  virtual void setClipboard(const std::string& i_text) = 0;
};

}  // namespace iv::logcat
