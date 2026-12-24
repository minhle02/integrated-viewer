#pragma once

#include <vector>

#include "iv/logcat/app/explorer/ExplorerState.h"
#include "iv/ports/TempFileStore.h"

namespace iv::apps {

// What a capture store lists, as the explorer's tree takes it.
class CaptureListing {
 public:
  // Every file of the store is a file of the tree, with its size.
  static logcat::FolderListing of(
      const std::vector<ports::StoredFile>& i_files);
};

}  // namespace iv::apps
