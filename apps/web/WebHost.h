#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "iv/logcat/app/Host.h"
#include "iv/platform/BrowserDownload.h"
#include "iv/platform/RemoteHostFiles.h"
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
  // list its folders, so this is the only one that can be browsed. i_saves is
  // where the files to download are made, and i_download hands them over: logs
  // can be saved where both are given, as a download. i_hostFiles is what a
  // remote engine's host lets the page do with its files, or null: its folder
  // is i_hostFolder, and its files can be listed and saved where it offers
  // those. The caller says which it offers, by giving i_hostFolder or not.
  WebHost(Choose i_choose, ui::Window& i_window, ports::Executor& i_pool,
          ports::TempFileStore* i_captures,
          std::filesystem::path i_capturesFolder,
          ports::TempFileStore* i_saves, platform::BrowserDownload* i_download,
          std::filesystem::path i_savesFolder,
          platform::RemoteHostFiles* i_hostFiles = nullptr,
          std::filesystem::path i_hostFolder = {});

  void chooseFiles(FilesDone i_done) override;
  void listFolder(const std::filesystem::path& i_folder,
                  ListDone i_done) override;
  void deleteCaptures(const std::vector<std::filesystem::path>& i_paths,
                      CapturesDone i_done) override;
  bool canSave() const override;
  void chooseSaveFile(const std::string& i_suggestedName,
                      FileNamed i_done) override;
  void saveFiles(const std::vector<std::filesystem::path>& i_sources,
                 const std::filesystem::path& i_destination,
                 Saved i_done) override;
  void setClipboard(const std::string& i_text) override;

 private:
  // Whether a path is the host's folder or inside it.
  bool isHostPath(const std::filesystem::path& i_path) const;

  Choose m_choose;
  ui::Window& m_window;
  ports::Executor& m_pool;
  ports::TempFileStore* m_captures;
  std::filesystem::path m_capturesFolder;
  ports::TempFileStore* m_saves;
  platform::BrowserDownload* m_download;
  std::filesystem::path m_savesFolder;
  platform::RemoteHostFiles* m_hostFiles;
  std::filesystem::path m_hostFolder;
  std::function<void(std::function<void()>)> m_post;
};

}  // namespace iv::web
