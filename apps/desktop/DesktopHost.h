#pragma once

#include <filesystem>
#include <functional>
#include <string>

#include "iv/logcat/app/Host.h"
#include "iv/ports/Executor.h"
#include "iv/ui/Window.h"

namespace iv::desktop {

// The file and folder choosers and the clipboard of the window, and the disk's
// folders, which it reads on a pool.
class DesktopHost final : public logcat::Host {
 public:
  // i_window and i_pool must outlive this object.
  DesktopHost(ui::Window& i_window, ports::Executor& i_pool);

  void chooseFiles(FilesDone i_done) override;
  bool canOpenFolders() const override { return true; }
  void chooseFolder(FolderDone i_done) override;
  void listFolder(const std::filesystem::path& i_folder,
                  ListDone i_done) override;
  void deleteFolder(const std::filesystem::path& i_folder,
                    DeleteDone i_done) override;
  void setClipboard(const std::string& i_text) override;

 private:
  // Runs i_work on the pool, and then i_done with what it made, on the window's
  // thread.
  void onPool(std::function<std::function<void()>()> i_work);

  ui::Window& m_window;
  ports::Executor& m_pool;
  std::function<void(std::function<void()>)> m_post;
};

}  // namespace iv::desktop
