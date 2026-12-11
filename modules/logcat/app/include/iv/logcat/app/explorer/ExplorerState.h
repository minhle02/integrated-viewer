#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <variant>
#include <vector>

#include "iv/base/Error.h"

namespace iv::logcat {

// The most entries of one folder that are kept. The rest are counted.
constexpr size_t EXPLORER_ENTRY_LIMIT = 2000U;

// The name of a folder of caches, which may be deleted from the tree.
inline const std::filesystem::path& cacheFolderName() {
  static const std::filesystem::path NAME = ".iv_cache";
  return NAME;
}

// How the folder of earlier streams is shown, in place of its path.
inline constexpr const char* PAST_STREAMING_LABEL = "past-streaming-data";

// One thing in a folder, as the host lists it.
struct ExplorerEntry {
  std::filesystem::path name;  // the name alone, not the path
  bool folder = false;
  uint64_t size = 0U;  // of a file, in bytes
};

// What a host says of a folder.
struct FolderListing {
  std::vector<ExplorerEntry> entries;
};

// The folder is being listed.
struct ListingLoading {};
// What is in the folder: folders first, then by name, and no more than the
// limit.
struct ListingDone {
  std::vector<ExplorerEntry> entries;
  size_t hidden = 0U;  // entries left out because of the limit
};
struct ListingFailed {
  base::Error error;
};
using Listing = std::variant<ListingLoading, ListingDone, ListingFailed>;

// A folder of caches the user asked to delete.
struct CacheDelete {
  std::filesystem::path path;
  // Confirmed, and the host is deleting it. Before that, the user is asked.
  bool started = false;
};

// Captures the user asked to delete, ticked in the folder of earlier streams.
struct CaptureDelete {
  std::vector<std::filesystem::path> paths;
  uint64_t bytes = 0U;  // what they take, for the question
  // Confirmed, and the host is deleting them. Before that, the user is asked.
  bool started = false;
};

// What the host says of captures it was asked to delete.
struct CaptureDeleteResult {
  std::vector<std::filesystem::path> removed;  // gone, also those already gone
  uint32_t kept = 0U;                // left because someone holds them open
  std::optional<base::Error> error;  // the first thing that went wrong
};

// What the tree shows, and what is ticked in it.
struct ExplorerState {
  // Set once: whether this app can ask the user for a folder. Not the web.
  bool canOpenFolders = false;
  // Where the captures of earlier streams are, if the app keeps them in a
  // folder of its own. It is the first root, shown as past-streaming-data, and
  // cannot be closed.
  std::optional<std::filesystem::path> pastStreaming;
  // The root of the files the host of a remote engine serves, named as the
  // engine opens them: the folder is the ticket's name. It comes before the
  // other roots, shown by its name, and cannot be closed. Its files can be
  // opened and saved, not deleted.
  std::optional<std::filesystem::path> hostFiles;
  std::vector<std::filesystem::path> roots;  // in the order they were added
  // A folder that was asked for, by its path. A folder never expanded is not
  // here.
  std::map<std::filesystem::path, Listing> listings;
  std::set<std::filesystem::path> expanded;  // folders, roots too
  std::set<std::filesystem::path> ticked;    // files
  std::optional<CacheDelete> deleting;
  std::optional<CaptureDelete> deletingCaptures;
  // Files in use: open, or the one a stream writes to. They cannot be ticked.
  // The app tells the explorer, which cannot see the other features.
  std::set<std::filesystem::path> busy;
  // The capture of a stream that has stopped while the log still shows it: it
  // may be opened, saved and deleted, but the log, which reads it, is closed
  // when it is deleted.
  std::set<std::filesystem::path> viewed;
  // The last thing that went wrong with a deletion, for the user to read.
  std::optional<base::Error> problem;
};

}  // namespace iv::logcat
