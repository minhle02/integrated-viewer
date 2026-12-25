#pragma once

#include <filesystem>

#include "WindowTask.h"
#include "iv/logcat/app/volumes/Volumes.h"
#include "iv/ports/Executor.h"
#include "iv/ports/TempFileStore.h"

namespace iv::desktop {

// The volumes of the desktop app: the folders of the disk the user opens, and
// the captures. The disk is read and written on a pool.
class DesktopVolumes {
 public:
  // i_pool must outlive the volumes, and i_captures if there is one: where
  // streams are written, in i_capturesFolder. i_post hands an answer to the
  // window's thread.
  static void addTo(logcat::Volumes& o_volumes, ports::Executor& i_pool,
                    const apps::WindowTask::Post& i_post,
                    ports::TempFileStore* const i_captures,
                    const std::filesystem::path& i_capturesFolder);
};

}  // namespace iv::desktop
