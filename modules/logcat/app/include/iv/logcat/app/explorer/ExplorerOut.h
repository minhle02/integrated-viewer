#pragma once

#include <filesystem>
#include <variant>
#include <vector>

// What the explorer asks of its parent.

namespace iv::logcat {

// Let the user choose a folder, and send FolderChosen.
struct FolderChoiceWanted {};
// List a folder, and send FolderListed.
struct FolderListWanted {
  std::filesystem::path path;
};
// Open these files in place of what is open: they go to the files feature,
// which puts them in order.
struct ExplorerOpenWanted {
  std::vector<std::filesystem::path> paths;
};
// Delete this folder of caches with all it holds, and send CacheDeleted.
struct CacheDeleteWanted {
  std::filesystem::path path;
};

// Delete these captures, and send CapturesDeleted.
struct CapturesDeleteWanted {
  std::vector<std::filesystem::path> paths;
};

// Save these files, in this order, as one file: the save feature asks where.
struct ExplorerSaveWanted {
  std::vector<std::filesystem::path> paths;
};

using ExplorerOut =
    std::variant<FolderChoiceWanted, FolderListWanted, ExplorerOpenWanted,
                 CacheDeleteWanted, CapturesDeleteWanted, ExplorerSaveWanted>;

}  // namespace iv::logcat
