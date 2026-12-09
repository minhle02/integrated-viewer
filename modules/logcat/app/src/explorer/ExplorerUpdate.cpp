#include "iv/logcat/app/explorer/ExplorerUpdate.h"

#include <algorithm>
#include <filesystem>
#include <format>
#include <iterator>
#include <utility>
#include <variant>
#include <vector>

#include "iv/logcat/app/explorer/ExplorerRows.h"

namespace iv::logcat {
namespace {

using Outs = std::vector<ExplorerOut>;

// Whether i_path is i_folder or is inside it.
bool within(const std::filesystem::path& i_path,
            const std::filesystem::path& i_folder) {
  return std::ranges::mismatch(i_folder, i_path).in1 == i_folder.end();
}

// A path without a separator at its end, so that one folder has one spelling.
std::filesystem::path plain(std::filesystem::path i_path) {
  i_path = i_path.lexically_normal();
  if (!i_path.has_filename() && i_path.has_parent_path()) {
    i_path = i_path.parent_path();
  }
  return i_path;
}

const ExplorerEntry* entryOf(const ExplorerState& i_state,
                             const std::filesystem::path& i_path) {
  const auto listing = i_state.listings.find(i_path.parent_path());
  if (listing == i_state.listings.end()) {
    return nullptr;
  }
  const auto* const done = std::get_if<ListingDone>(&listing->second);
  if (done == nullptr) {
    return nullptr;
  }
  const auto found = std::ranges::find(done->entries, i_path.filename(),
                                       &ExplorerEntry::name);
  return found == done->entries.end() ? nullptr : &*found;
}

bool isRoot(const ExplorerState& i_state,
            const std::filesystem::path& i_path) {
  return std::ranges::contains(i_state.roots, i_path);
}

// A root, or a folder that its parent lists.
bool isFolder(const ExplorerState& i_state,
              const std::filesystem::path& i_path) {
  if (isRoot(i_state, i_path)) {
    return true;
  }
  const ExplorerEntry* const entry = entryOf(i_state, i_path);
  return entry != nullptr && entry->folder;
}

bool isFile(const ExplorerState& i_state, const std::filesystem::path& i_path) {
  const ExplorerEntry* const entry = entryOf(i_state, i_path);
  return entry != nullptr && !entry->folder;
}

// Forgets a folder and all that is under it.
void forget(ExplorerState& o_state, const std::filesystem::path& i_folder) {
  std::erase_if(o_state.listings,
                [&](const auto& i_one) { return within(i_one.first, i_folder); });
  std::erase_if(o_state.expanded,
                [&](const auto& i_path) { return within(i_path, i_folder); });
  std::erase_if(o_state.ticked,
                [&](const auto& i_path) { return within(i_path, i_folder); });
}

void list(ExplorerState& o_state, const std::filesystem::path& i_folder,
          Outs& o_out) {
  o_state.listings[i_folder] = ListingLoading{};
  o_out.emplace_back(FolderListWanted{i_folder});
}

// One function for each message. A message without one stops the build.

void on(const ExplorerStarted& i_msg, ExplorerState& o_state, Outs&) {
  o_state.canOpenFolders = i_msg.canOpenFolders;
  // Each is a root that is there from the start, before those the user opens.
  const auto addFirst = [&o_state](
                            const std::optional<std::filesystem::path>& i_given,
                            std::optional<std::filesystem::path>& o_root) {
    if (!i_given || o_root) {
      return;
    }
    o_root = plain(*i_given);
    if (!isRoot(o_state, *o_root)) {
      o_state.roots.insert(o_state.roots.begin(), *o_root);
    }
  };
  addFirst(i_msg.pastStreaming, o_state.pastStreaming);
  addFirst(i_msg.hostFiles, o_state.hostFiles);
}

void on(const FolderPressed&, ExplorerState& o_state, Outs& o_out) {
  if (o_state.canOpenFolders) {
    o_out.emplace_back(FolderChoiceWanted{});
  }
}

void on(const FolderChosen& i_msg, ExplorerState& o_state, Outs& o_out) {
  if (!i_msg.path || i_msg.path->empty()) {
    return;
  }
  const std::filesystem::path root = plain(*i_msg.path);
  if (isRoot(o_state, root)) {
    return;
  }
  o_state.roots.push_back(root);
  o_state.expanded.insert(root);
  list(o_state, root, o_out);
}

void on(const RootRemoved& i_msg, ExplorerState& o_state, Outs&) {
  if (!isRoot(o_state, i_msg.path) || i_msg.path == o_state.pastStreaming ||
      i_msg.path == o_state.hostFiles) {
    return;
  }
  std::erase(o_state.roots, i_msg.path);
  forget(o_state, i_msg.path);
  if (o_state.deleting && !o_state.deleting->started &&
      within(o_state.deleting->path, i_msg.path)) {
    o_state.deleting.reset();
  }
}

void on(const NodeToggled& i_msg, ExplorerState& o_state, Outs& o_out) {
  if (!isFolder(o_state, i_msg.path)) {
    return;
  }
  if (o_state.expanded.erase(i_msg.path) > 0U) {
    return;
  }
  o_state.expanded.insert(i_msg.path);
  if (!o_state.listings.contains(i_msg.path)) {
    list(o_state, i_msg.path, o_out);
  }
}

void on(const NodeTicked& i_msg, ExplorerState& o_state, Outs&) {
  if (o_state.listings.contains(i_msg.path)) {
    const std::vector<std::filesystem::path> files =
        ExplorerRows::filesUnder(o_state, i_msg.path);
    const bool all = std::ranges::all_of(
        files, [&](const auto& i_file) { return o_state.ticked.contains(i_file); });
    for (const std::filesystem::path& file : files) {
      if (all) {
        o_state.ticked.erase(file);
      } else {
        o_state.ticked.insert(file);
      }
    }
    return;
  }
  if (!isFile(o_state, i_msg.path) || o_state.busy.contains(i_msg.path)) {
    return;
  }
  if (o_state.ticked.erase(i_msg.path) == 0U) {
    o_state.ticked.insert(i_msg.path);
  }
}

// By file name as written, then by path: as the files are put in order to be
// opened.
void on(const SaveTickedPressed&, ExplorerState& o_state, Outs& o_out) {
  // Only what the app wrote itself, the captures of earlier streams, or what
  // a host serves.
  if (!ExplorerRows::savable(o_state)) {
    return;
  }
  std::vector<std::filesystem::path> files(o_state.ticked.begin(),
                                           o_state.ticked.end());
  std::ranges::sort(files, [](const std::filesystem::path& i_left,
                              const std::filesystem::path& i_right) {
    return std::pair(i_left.filename(), i_left) <
           std::pair(i_right.filename(), i_right);
  });
  o_out.emplace_back(ExplorerSaveWanted{std::move(files)});
}

void on(const FileOpened& i_msg, ExplorerState& o_state, Outs& o_out) {
  if (isFile(o_state, i_msg.path)) {
    o_out.emplace_back(ExplorerOpenWanted{{i_msg.path}});
  }
}

void on(const Refreshed& i_msg, ExplorerState& o_state, Outs& o_out) {
  if (isFolder(o_state, i_msg.path)) {
    list(o_state, i_msg.path, o_out);
  }
}

void on(const OpenPressed&, ExplorerState& o_state, Outs& o_out) {
  if (o_state.ticked.empty()) {
    return;
  }
  o_out.emplace_back(ExplorerOpenWanted{
      {o_state.ticked.begin(), o_state.ticked.end()}});
  o_state.ticked.clear();
}

// Folders first, then by name as written.
void sortEntries(std::vector<ExplorerEntry>& o_entries) {
  std::ranges::sort(o_entries, [](const ExplorerEntry& i_left,
                                  const ExplorerEntry& i_right) {
    if (i_left.folder != i_right.folder) {
      return i_left.folder;
    }
    return i_left.name < i_right.name;
  });
}

void on(const FolderListed& i_msg, ExplorerState& o_state, Outs&) {
  const auto listing = o_state.listings.find(i_msg.path);
  // Left over from a folder that was forgotten, or asked for again.
  if (listing == o_state.listings.end() ||
      !std::holds_alternative<ListingLoading>(listing->second)) {
    return;
  }
  if (!i_msg.listing) {
    // No stream has been captured yet, so the folder is not there: it is empty.
    const bool none = i_msg.path == o_state.pastStreaming &&
                      i_msg.listing.error().code == base::ERROR_CODE_NOT_FOUND;
    if (none) {
      listing->second = ListingDone{};
    } else {
      listing->second = ListingFailed{i_msg.listing.error()};
    }
    return;
  }
  ListingDone done{i_msg.listing->entries, 0U};
  sortEntries(done.entries);
  if (done.entries.size() > EXPLORER_ENTRY_LIMIT) {
    done.hidden = done.entries.size() - EXPLORER_ENTRY_LIMIT;
    done.entries.resize(EXPLORER_ENTRY_LIMIT);
  }
  // A file that is gone cannot stay ticked.
  std::erase_if(o_state.ticked, [&](const std::filesystem::path& i_file) {
    return i_file.parent_path() == i_msg.path &&
           !std::ranges::contains(done.entries, i_file.filename(),
                                  &ExplorerEntry::name);
  });
  listing->second = std::move(done);
}

void on(const CacheDeletePressed& i_msg, ExplorerState& o_state, Outs&) {
  if (o_state.deleting || o_state.deletingCaptures ||
      i_msg.path.filename() != cacheFolderName() ||
      !isFolder(o_state, i_msg.path)) {
    return;
  }
  o_state.problem.reset();
  o_state.deleting = CacheDelete{i_msg.path, false};
}

void on(const CacheDeleteConfirmed&, ExplorerState& o_state, Outs& o_out) {
  if (!o_state.deleting || o_state.deleting->started) {
    return;
  }
  o_state.deleting->started = true;
  o_out.emplace_back(CacheDeleteWanted{o_state.deleting->path});
}

void on(const CacheDeleteCancelled&, ExplorerState& o_state, Outs&) {
  if (o_state.deleting && !o_state.deleting->started) {
    o_state.deleting.reset();
  }
}

void on(const CacheDeleted& i_msg, ExplorerState& o_state, Outs& o_out) {
  if (!o_state.deleting || !o_state.deleting->started ||
      o_state.deleting->path != i_msg.path) {
    return;
  }
  o_state.deleting.reset();
  if (i_msg.error) {
    o_state.problem = i_msg.error;
    return;
  }
  const bool root = isRoot(o_state, i_msg.path);
  forget(o_state, i_msg.path);
  if (root) {
    std::erase(o_state.roots, i_msg.path);
    return;
  }
  // The folder it was in has one entry less.
  if (o_state.listings.contains(i_msg.path.parent_path())) {
    list(o_state, i_msg.path.parent_path(), o_out);
  }
}

void on(const ExplorerProblemDismissed&, ExplorerState& o_state, Outs&) {
  o_state.problem.reset();
}

// What the listing of the folder of earlier streams says of a file's size.
uint64_t sizeOf(const ExplorerState& i_state,
                const std::filesystem::path& i_file) {
  const ExplorerEntry* const entry = entryOf(i_state, i_file);
  return entry == nullptr ? 0U : entry->size;
}

void on(const DeletePressed&, ExplorerState& o_state, Outs&) {
  if (o_state.deleting || o_state.deletingCaptures ||
      !ExplorerRows::deletable(o_state)) {
    return;
  }
  CaptureDelete asked;
  for (const std::filesystem::path& file : o_state.ticked) {
    asked.paths.push_back(file);
    asked.bytes += sizeOf(o_state, file);
  }
  o_state.problem.reset();
  o_state.deletingCaptures = std::move(asked);
}

void on(const CapturesDeleteConfirmed&, ExplorerState& o_state, Outs& o_out) {
  if (!o_state.deletingCaptures || o_state.deletingCaptures->started) {
    return;
  }
  o_state.deletingCaptures->started = true;
  o_out.emplace_back(CapturesDeleteWanted{o_state.deletingCaptures->paths});
}

void on(const CapturesDeleteCancelled&, ExplorerState& o_state, Outs&) {
  if (o_state.deletingCaptures && !o_state.deletingCaptures->started) {
    o_state.deletingCaptures.reset();
  }
}

void on(const CapturesDeleted& i_msg, ExplorerState& o_state, Outs& o_out) {
  if (!o_state.deletingCaptures || !o_state.deletingCaptures->started) {
    return;
  }
  o_state.deletingCaptures.reset();
  for (const std::filesystem::path& file : i_msg.result.removed) {
    o_state.ticked.erase(file);
  }
  if (i_msg.result.error) {
    o_state.problem = i_msg.result.error;
  } else if (i_msg.result.kept > 0U) {
    o_state.problem = base::Error{
        base::ERROR_CODE_IO,
        std::format("{} kept: in use by another window.", i_msg.result.kept)};
  }
  // The folder has fewer files now.
  if (o_state.pastStreaming && o_state.listings.contains(*o_state.pastStreaming)) {
    list(o_state, *o_state.pastStreaming, o_out);
  }
}

void on(const ExplorerBusyChanged& i_msg, ExplorerState& o_state, Outs&) {
  o_state.busy = i_msg.busy;
  o_state.viewed = i_msg.viewed;
  std::erase_if(o_state.ticked, [&](const std::filesystem::path& i_file) {
    return o_state.busy.contains(i_file);
  });
  // What is asked about, and not yet confirmed, leaves out what is in use now.
  if (o_state.deletingCaptures && !o_state.deletingCaptures->started) {
    CaptureDelete& asked = *o_state.deletingCaptures;
    std::erase_if(asked.paths, [&](const std::filesystem::path& i_file) {
      if (!o_state.busy.contains(i_file)) {
        return false;
      }
      asked.bytes -= std::min(asked.bytes, sizeOf(o_state, i_file));
      return true;
    });
    if (asked.paths.empty()) {
      o_state.deletingCaptures.reset();
    }
  }
}

}  // namespace

mvu::Step<ExplorerState, ExplorerOut> ExplorerUpdate::apply(
    ExplorerState i_state, const ExplorerMsg& i_msg) {
  Outs out;
  std::visit([&i_state, &out](const auto& i_one) { on(i_one, i_state, out); },
             i_msg);
  return {std::move(i_state), std::move(out)};
}

}  // namespace iv::logcat
