#pragma once

#include <cstdint>
#include <variant>
#include <vector>

#include "iv/logcat/app/explorer/SourceEntry.h"
#include "iv/logcat/app/volumes/FolderRef.h"
#include "iv/logcat/app/volumes/VolumeFiles.h"
#include "iv/ports/FileRef.h"

// What the explorer asks of its parent.

namespace iv::logcat {

// Let the user choose a folder, and send FolderChosen.
struct FolderChoiceWanted {};
// List a folder, and send FolderListed.
struct FolderListWanted {
  FolderRef folder;
};
// Open these files in place of what is open: they go to the files feature,
// which puts them in order.
struct ExplorerOpenWanted {
  std::vector<ports::FileRef> files;
};
// Delete this folder of caches with all it holds, and send CacheDeleted.
struct CacheDeleteWanted {
  FolderRef folder;
};

// Delete these captures, and send CapturesDeleted.
struct CapturesDeleteWanted {
  VolumeFiles files;
};

// Save these files, in this order, as one file: the save feature asks where.
struct ExplorerSaveWanted {
  VolumeFiles files;
};

// Show these files of a source, as they are.
struct SourceOpenWanted {
  SourceFiles files;
};
// Let the source save these files.
struct SourceSaveWanted {
  SourceFiles files;
};
// End the source, and delete its download.
struct SourceRemoveWanted {
  uint64_t source = 0U;
};

using ExplorerOut =
    std::variant<FolderChoiceWanted, FolderListWanted, ExplorerOpenWanted,
                 CacheDeleteWanted, CapturesDeleteWanted, ExplorerSaveWanted,
                 SourceOpenWanted, SourceSaveWanted, SourceRemoveWanted>;

}  // namespace iv::logcat
