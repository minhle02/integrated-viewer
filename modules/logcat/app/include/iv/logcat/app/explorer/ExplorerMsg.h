#pragma once

#include <expected>
#include <filesystem>
#include <optional>
#include <set>
#include <variant>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/app/explorer/ExplorerState.h"
#include "iv/logcat/app/volumes/FolderRef.h"
#include "iv/logcat/app/volumes/VolumeSpec.h"
#include "iv/ports/FileRef.h"

namespace iv::logcat {

// The app has started: these are the volumes the tree shows.
struct ExplorerStarted {
  std::vector<VolumeSpec> volumes;
};
// The user asks to choose a folder.
struct FolderPressed {};
// What was chosen. None if the choice was given up.
struct FolderChosen {
  std::optional<std::filesystem::path> path;
};
// A root is closed.
struct RootRemoved {
  FolderRef folder;
};
// A folder is opened or closed.
struct FolderToggled {
  FolderRef folder;
};
// A file is ticked or not.
struct FileTicked {
  ports::FileRef file;
};
// A folder is ticked or not: all its files that are listed.
struct FolderTicked {
  FolderRef folder;
};
// A file is double-clicked: open it alone.
struct FileOpened {
  ports::FileRef file;
};
// The user asks to list a folder again.
struct Refreshed {
  FolderRef folder;
};
// The ticked files are opened.
struct OpenPressed {};
// The ticked files are saved as one file.
struct SaveTickedPressed {};
// From the volume: what is in a folder, or why it cannot be said.
struct FolderListed {
  FolderRef folder;
  std::expected<FolderListing, base::Error> listing;
};
// The user asks to delete a folder of caches.
struct CacheDeletePressed {
  FolderRef folder;
};
struct CacheDeleteConfirmed {};
struct CacheDeleteCancelled {};
// From the volume: the folder is gone, or why it is not.
struct CacheDeleted {
  FolderRef folder;
  std::optional<base::Error> error;
};
struct ExplorerProblemDismissed {};
// The user asks to delete the ticked captures.
struct DeletePressed {};
struct CapturesDeleteConfirmed {};
struct CapturesDeleteCancelled {};
// From the volume: what became of the captures.
struct CapturesDeleted {
  CaptureDeleteResult result;
};
// From the app: these files are in use now, and no others; and these are
// shown by the log without anything being written to them.
struct ExplorerBusyChanged {
  std::set<std::filesystem::path> busy;
  std::set<std::filesystem::path> viewed;
};

using ExplorerMsg =
    std::variant<ExplorerStarted, FolderPressed, FolderChosen, RootRemoved,
                 FolderToggled, FileTicked, FolderTicked, FileOpened, Refreshed,
                 OpenPressed, FolderListed, CacheDeletePressed,
                 CacheDeleteConfirmed, CacheDeleteCancelled, CacheDeleted,
                 ExplorerProblemDismissed, DeletePressed,
                 CapturesDeleteConfirmed, CapturesDeleteCancelled,
                 CapturesDeleted, ExplorerBusyChanged, SaveTickedPressed>;

}  // namespace iv::logcat
