#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "iv/logcat/app/Host.h"
#include "iv/ports/Executor.h"
#include "iv/ports/TempFileStore.h"
#include "iv/ui/Window.h"

namespace iv::web {

// The files to open, and the clipboard. The files are those picked in the
// browser's chooser, or the names of the host of a remote engine.
class WebHost final : public logcat::Host {
 public:
  // Asks for files, and calls back once, later, with them, or with none.
  using Choose = std::function<void(
      std::function<void(std::vector<std::filesystem::path>)>)>;

  // i_window and i_pool must outlive this object, and what i_choose uses too.
  // i_captures is where streams are written, or null if none are, and
  // i_capturesFolder is the folder of its files in paths. The browser cannot
  // list its folders, so this is the only one that can be browsed.
  WebHost(Choose i_choose, ui::Window& i_window, ports::Executor& i_pool,
          ports::TempFileStore* i_captures,
          std::filesystem::path i_capturesFolder);

  void chooseFiles(FilesDone i_done) override;
  void listFolder(const std::filesystem::path& i_folder,
                  ListDone i_done) override;
  void deleteCaptures(const std::vector<std::filesystem::path>& i_paths,
                      CapturesDone i_done) override;
  void setClipboard(const std::string& i_text) override;

 private:
  Choose m_choose;
  ui::Window& m_window;
  ports::Executor& m_pool;
  ports::TempFileStore* m_captures;
  std::filesystem::path m_capturesFolder;
  std::function<void(std::function<void()>)> m_post;
};

}  // namespace iv::web
