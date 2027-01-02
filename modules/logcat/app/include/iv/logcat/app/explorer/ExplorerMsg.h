#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <set>
#include <variant>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/app/explorer/ExplorerState.h"
#include "iv/logcat/app/explorer/SourceEntry.h"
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
// Folders dropped on the log. Where no folder can be opened, such as in a
// browser, the explorer says so.
struct FoldersDropped {
  std::vector<std::filesystem::path> paths;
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
// From who adds them: these sources are there now, and no others.
struct SourcesListed {
  std::vector<SourceEntry> sources;
};
// A source is opened in the tree or closed: its files show under it.
struct SourceToggled {
  uint64_t source = 0U;
};
// A source is ticked or not: all its files.
struct SourceTicked {
  uint64_t source = 0U;
};
// A file of a source, by its place.
struct SourceFile {
  uint64_t source = 0U;
  size_t index = 0U;
};
struct SourceFileTicked {
  SourceFile file;
};
// A file of a source is double-clicked: open it alone.
struct SourceFileOpened {
  SourceFile file;
};
// The user asks for the log of all files of a source.
struct SourceOpenPressed {
  uint64_t source = 0U;
};
// The user asks that a source goes. For a download, a question comes first.
struct SourceRemovePressed {
  uint64_t source = 0U;
};
struct SourceDeleteConfirmed {};
struct SourceDeleteCancelled {};
// From who removed a source: its files are still there.
struct SourceDeleteFailed {
  base::Error why;
};

using ExplorerMsg = std::variant<
    ExplorerStarted, FolderPressed, FolderChosen, FoldersDropped, RootRemoved,
    FolderToggled, FileTicked, FolderTicked, FileOpened, Refreshed, OpenPressed,
    FolderListed, CacheDeletePressed, CacheDeleteConfirmed,
    CacheDeleteCancelled, CacheDeleted, ExplorerProblemDismissed, DeletePressed,
    CapturesDeleteConfirmed, CapturesDeleteCancelled, CapturesDeleted,
    ExplorerBusyChanged, SaveTickedPressed, SourcesListed, SourceToggled,
    SourceTicked, SourceFileTicked, SourceFileOpened, SourceOpenPressed,
    SourceRemovePressed, SourceDeleteConfirmed, SourceDeleteCancelled,
    SourceDeleteFailed>;

}  // namespace iv::logcat
