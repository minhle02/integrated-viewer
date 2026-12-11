#pragma once

#include <filesystem>

#include "WindowTask.h"
#include "iv/logcat/app/volumes/VolumeSpec.h"
#include "iv/logcat/app/volumes/Volumes.h"
#include "iv/ports/Executor.h"
#include "iv/ports/TempFileStore.h"

namespace iv::apps {

// The captures of a store as a volume, as far as all apps do it alike: one
// folder, whose files are listed and deleted. How they are saved is the app's
// own.
class CaptureVolume {
 public:
  // What the app shows of the captures kept in i_folder: a root that stays,
  // named past-streaming-data.
  static logcat::VolumeSpec spec(std::filesystem::path i_folder,
                                 const logcat::SaveKind i_save);

  // The work waits for the disk or the browser, so it is run on i_pool, and
  // its answers are handed to i_post. i_store and i_pool must outlive the ops.
  static logcat::VolumeOps ops(ports::TempFileStore& i_store,
                               ports::Executor& i_pool,
                               const WindowTask::Post& i_post);
};

}  // namespace iv::apps
