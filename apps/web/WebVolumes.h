#pragma once

#include <filesystem>
#include <functional>

#include "WindowTask.h"
#include "iv/logcat/app/volumes/Volumes.h"
#include "iv/platform/BrowserDownload.h"
#include "iv/platform/RemoteHostFiles.h"
#include "iv/ports/Executor.h"
#include "iv/ports/TempFileStore.h"

namespace iv::web {

// The volumes of the web app. A browser opens no folder of its own, so a page
// shows only the captures it keeps, and the files of a remote host. Both are
// saved as downloads.
class WebVolumes {
 public:
  // How the captures are saved: joined into a file of i_saves, which is in
  // i_savesFolder, and handed to the browser.
  struct Downloads {
    ports::TempFileStore& saves;
    std::filesystem::path savesFolder;
    platform::BrowserDownload& download;
  };

  // The captures of a page with devices. i_captures, i_pool and what
  // i_downloads refers to must outlive the volumes. i_post hands an answer to
  // the window's thread, and i_wake asks for a frame after one that comes
  // between frames.
  static void addCaptures(logcat::Volumes& o_volumes,
                          ports::TempFileStore& i_captures,
                          const std::filesystem::path& i_capturesFolder,
                          const Downloads& i_downloads, ports::Executor& i_pool,
                          const apps::WindowTask::Post& i_post,
                          const std::function<void()>& i_wake);

  // The files of a remote host, if it offers a listing of them. i_files must
  // outlive the volumes.
  static void addHost(logcat::Volumes& o_volumes,
                      platform::RemoteHostFiles& i_files,
                      const std::function<void()>& i_wake);
};

}  // namespace iv::web
