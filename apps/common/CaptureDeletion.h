#pragma once

#include <filesystem>
#include <vector>

#include "iv/logcat/app/explorer/ExplorerState.h"
#include "iv/ports/TempFileStore.h"

namespace iv::apps {

// Deletes captures from the store that wrote them, one by one. It waits for the
// disk or the browser, so not on the window's thread.
class CaptureDeletion {
 public:
  // Those removed, or found gone, are in the result's removed. Those held open
  // are counted as kept. A file the store refuses, as it is not one of its own,
  // or cannot delete, is the result's first error, and the others go on.
  static logcat::CaptureDeleteResult run(
      ports::TempFileStore& o_store,
      const std::vector<std::filesystem::path>& i_paths);
};

}  // namespace iv::apps
