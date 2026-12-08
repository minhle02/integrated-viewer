#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "iv/logcat/app/Host.h"
#include "iv/ports/TempFileStore.h"
#include "iv/ports/Executor.h"
#include "iv/ui/Window.h"

namespace iv::desktop {

// The file and folder choosers and the clipboard of the window, and the disk's
// folders, which it reads on a pool.
class DesktopHost final : public logcat::Host {
 public:
  // i_window and i_pool must outlive this object. i_captures is where streams
  // are written, or null if none are: its folder, i_capturesFolder, is listed
  // as the store lists it, and its files are the only ones deleteCaptures
  // deletes.
  DesktopHost(ui::Window& i_window, ports::Executor& i_pool,
              ports::TempFileStore* i_captures,
              std::filesystem::path i_capturesFolder);

  void chooseFiles(FilesDone i_done) override;
  bool canOpenFolders() const override { return true; }
  void chooseFolder(FolderDone i_done) override;
  void listFolder(const std::filesystem::path& i_folder,
                  ListDone i_done) override;
  void deleteFolder(const std::filesystem::path& i_folder,
                    DeleteDone i_done) override;
  void deleteCaptures(const std::vector<std::filesystem::path>& i_paths,
                      CapturesDone i_done) override;
  bool canSave() const override { return true; }
  void chooseSaveFile(const std::string& i_suggestedName,
                      FileNamed i_done) override;
  void saveFiles(const std::vector<std::filesystem::path>& i_sources,
                 const std::filesystem::path& i_destination,
                 Saved i_done) override;
  void setClipboard(const std::string& i_text) override;

 private:
  // Runs i_work on the pool, and what it makes on the window's thread.
  void onPool(std::function<std::function<void()>()> i_work);

  ui::Window& m_window;
  ports::Executor& m_pool;
  ports::TempFileStore* m_captures;
  std::filesystem::path m_capturesFolder;
  std::function<void(std::function<void()>)> m_post;
};

}  // namespace iv::desktop
