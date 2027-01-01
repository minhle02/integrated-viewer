#pragma once

#include <functional>

#include "PluginTempFiles.h"
#include "WebVolumes.h"
#include "WindowTask.h"
#include "iv/ports/Executor.h"
#include "iv/ports/FileSystem.h"

namespace iv::web {

// How the temporary files of the plugins are saved on a page: as a download.
// The browser takes one file as it is. More files are joined first, into a file
// of the saves.
class WebTempSave {
 public:
  // The files, the pool and what i_downloads refers to must outlive the
  // function. i_wake asks for a frame after an answer between frames.
  static apps::PluginTempFiles::Save make(
      ports::FileSystem& i_files, const WebVolumes::Downloads& i_downloads,
      ports::Executor& i_pool, apps::WindowTask::Post i_post,
      std::function<void()> i_wake);
};

}  // namespace iv::web
