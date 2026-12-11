#pragma once

#include <expected>
#include <filesystem>
#include <optional>
#include <set>
#include <variant>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/app/explorer/ExplorerState.h"

namespace iv::logcat {

// The app learns whether it can ask the user for a folder.
struct ExplorerStarted {
  bool canOpenFolders = false;
  // The folder of the captures of earlier streams, if there is one.
  std::optional<std::filesystem::path> pastStreaming;
  // The root folder of the files a host serves to a remote engine, if there is
  // one. Its files are named as the engine opens them.
  std::optional<std::filesystem::path> hostFiles;
};
// The user asks to choose a folder.
struct FolderPressed {};
// What was chosen. None if the choice was given up.
struct FolderChosen {
  std::optional<std::filesystem::path> path;
};
// A root is closed.
struct RootRemoved {
  std::filesystem::path path;
};
// A folder is opened or closed.
struct NodeToggled {
  std::filesystem::path path;
};
// A file, or a folder with all its files that are listed, is ticked or not.
struct NodeTicked {
  std::filesystem::path path;
};
// A file is double-clicked: open it alone.
struct FileOpened {
  std::filesystem::path path;
};
// The user asks to list a folder again.
struct Refreshed {
  std::filesystem::path path;
};
// The ticked files are opened.
struct OpenPressed {};
// The ticked files are saved as one file.
struct SaveTickedPressed {};
// From the host: what is in a folder, or why it cannot be said.
struct FolderListed {
  std::filesystem::path path;
  std::expected<FolderListing, base::Error> listing;
};
// The user asks to delete a folder of caches.
struct CacheDeletePressed {
  std::filesystem::path path;
};
struct CacheDeleteConfirmed {};
struct CacheDeleteCancelled {};
// From the host: the folder is gone, or why it is not.
struct CacheDeleted {
  std::filesystem::path path;
  std::optional<base::Error> error;
};
struct ExplorerProblemDismissed {};
// The user asks to delete the ticked captures.
struct DeletePressed {};
struct CapturesDeleteConfirmed {};
struct CapturesDeleteCancelled {};
// From the host: what became of the captures.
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
                 NodeToggled, NodeTicked, FileOpened, Refreshed, OpenPressed,
                 FolderListed, CacheDeletePressed, CacheDeleteConfirmed,
                 CacheDeleteCancelled, CacheDeleted, ExplorerProblemDismissed,
                 DeletePressed, CapturesDeleteConfirmed,
                 CapturesDeleteCancelled, CapturesDeleted, ExplorerBusyChanged,
                 SaveTickedPressed>;

}  // namespace iv::logcat
