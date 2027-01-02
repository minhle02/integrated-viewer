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
#include "iv/logcat/app/explorer/SourceEntry.h"
#include "iv/logcat/app/volumes/FolderRef.h"
#include "iv/logcat/app/volumes/Listing.h"
#include "iv/logcat/app/volumes/VolumeFiles.h"
#include "iv/logcat/app/volumes/VolumeSpec.h"
#include "iv/ports/FileRef.h"

namespace iv::logcat {

// The most entries of one folder that are kept. The rest are counted.
constexpr size_t EXPLORER_ENTRY_LIMIT = 2000U;

// The name of a folder of caches, which may be deleted from the tree.
inline const std::filesystem::path& cacheFolderName() {
  static const std::filesystem::path name = ".iv_cache";
  return name;
}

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
  FolderRef folder;
  // Confirmed, and its volume is deleting it. Before that, the user is asked.
  bool started = false;
};

// Files the user asked to delete: captures, ticked.
struct CaptureDelete {
  VolumeFiles files;
  uint64_t bytes = 0U;  // what they take, for the question
  // Confirmed, and their volume is deleting them. Before that, the user is
  // asked.
  bool started = false;
};

// A source in the tree, as a root.
struct ExplorerSource {
  SourceEntry entry;
  bool expanded = true;
  std::set<size_t> ticked{};  // places in the files of the entry
};

// What the tree shows, and what is ticked in it.
struct ExplorerState {
  // Set once, as the app starts: the volumes the tree shows, and what each can
  // do.
  std::vector<VolumeSpec> volumes;
  // The folder of each volume that has one comes first, in the order of the
  // volumes, and cannot be closed. Then those the user opened, in the order
  // they were added.
  std::vector<FolderRef> roots;
  // Those that are there, in the order they were added. They come after the
  // roots that cannot be closed.
  std::vector<ExplorerSource> sources;
  // The download that the user asked to delete, until they answer.
  std::optional<uint64_t> deletingSource;
  // A folder that was asked for. A folder never expanded is not here.
  std::map<FolderRef, Listing> listings;
  std::set<FolderRef> expanded;  // roots too
  std::set<ports::FileRef> ticked;
  std::optional<CacheDelete> deleting;
  std::optional<CaptureDelete> deletingCaptures;
  // Files in use: open, or the one a stream writes to. They cannot be ticked,
  // in whichever tree shows them, so they are paths alone. The app tells the
  // explorer, which cannot see the other features.
  std::set<std::filesystem::path> busy;
  // The capture of a stream that has stopped while the log still shows it: it
  // may be opened, saved and deleted, but the log, which reads it, is closed
  // when it is deleted.
  std::set<std::filesystem::path> viewed;
  // The last thing that went wrong with a deletion, for the user to read.
  std::optional<base::Error> problem;
};

}  // namespace iv::logcat
