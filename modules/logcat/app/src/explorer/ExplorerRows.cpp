#include "iv/logcat/app/explorer/ExplorerRows.h"

#include <algorithm>
#include <variant>

namespace iv::logcat {
namespace {

bool within(const std::filesystem::path& i_path,
            const std::filesystem::path& i_folder) {
  const auto ends = std::ranges::mismatch(i_folder, i_path);
  return ends.in1 == i_folder.end();
}

// Whether a root is the one its volume always shows.
bool isFixed(const ExplorerState& i_state, const FolderRef& i_root) {
  const VolumeSpec* const volume =
      ExplorerRows::volumeOf(i_state, i_root.volume);
  return volume != nullptr && volume->root == i_root.path;
}

struct Walk {
  const ExplorerState& state;
  std::vector<ExplorerRow>& rows;

  void folder(const FolderRef& i_folder, const std::filesystem::path& i_name,
              const uint32_t i_depth, const bool i_root) const {
    const auto listing = state.listings.find(i_folder);
    const bool expanded = state.expanded.contains(i_folder);
    const std::vector<ports::FileRef> files =
        ExplorerRows::filesUnder(state, i_folder);
    const VolumeSpec* const volume =
        ExplorerRows::volumeOf(state, i_folder.volume);
    ExplorerRow row;
    row.kind = EXPLORER_ROW_FOLDER;
    row.volume = i_folder.volume;
    row.path = i_folder.path;
    row.name = i_name;
    row.depth = i_depth;
    row.root = i_root;
    row.permanent = i_root && isFixed(state, i_folder);
    row.expanded = expanded;
    row.loading = listing != state.listings.end() &&
                  std::holds_alternative<ListingLoading>(listing->second);
    row.ticked = !files.empty() &&
                 std::ranges::all_of(files, [this](const auto& i_file) {
                   return state.ticked.contains(i_file);
                 });
    row.deletable = volume != nullptr && volume->deletesCaches &&
                    i_name == cacheFolderName();
    rows.push_back(std::move(row));
    if (!expanded || listing == state.listings.end()) {
      return;
    }
    if (const auto* const failed =
            std::get_if<ListingFailed>(&listing->second)) {
      ExplorerRow bad;
      bad.kind = EXPLORER_ROW_FAILED;
      bad.volume = i_folder.volume;
      bad.path = i_folder.path;
      bad.depth = i_depth + 1U;
      bad.error = failed->error;
      rows.push_back(std::move(bad));
      return;
    }
    if (const auto* const done = std::get_if<ListingDone>(&listing->second)) {
      children(i_folder, *done, i_depth + 1U);
    }
  }

  void children(const FolderRef& i_folder, const ListingDone& i_done,
                const uint32_t i_depth) const {
    for (const ExplorerEntry& entry : i_done.entries) {
      const std::filesystem::path path = i_folder.path / entry.name;
      if (entry.folder) {
        folder(FolderRef{i_folder.volume, path}, entry.name, i_depth, false);
        continue;
      }
      ExplorerRow row;
      row.kind = EXPLORER_ROW_FILE;
      row.volume = i_folder.volume;
      row.path = path;
      row.name = entry.name;
      row.depth = i_depth;
      row.busy = state.busy.contains(path);
      row.ticked = state.ticked.contains(ports::FileRef{i_folder.volume, path});
      row.size = entry.size;
      rows.push_back(std::move(row));
    }
    if (i_done.hidden > 0U) {
      ExplorerRow more;
      more.kind = EXPLORER_ROW_MORE;
      more.volume = i_folder.volume;
      more.path = i_folder.path;
      more.depth = i_depth;
      more.hidden = i_done.hidden;
      rows.push_back(std::move(more));
    }
  }
};

}  // namespace

std::vector<ExplorerRow> ExplorerRows::of(const ExplorerState& i_state) {
  std::vector<ExplorerRow> rows;
  const Walk walk{i_state, rows};
  for (const FolderRef& root : i_state.roots) {
    // A root is shown by its whole path, so two with one name differ, unless
    // its volume has a name for it.
    const VolumeSpec* const volume = volumeOf(i_state, root.volume);
    const bool named = isFixed(i_state, root) && !volume->label.empty();
    walk.folder(root, named ? std::filesystem::path(volume->label) : root.path,
                0U, true);
  }
  return rows;
}

bool ExplorerRows::canOpenFolders(const ExplorerState& i_state) {
  return std::ranges::any_of(i_state.volumes, &VolumeSpec::opensFolders);
}

const VolumeSpec* ExplorerRows::volumeOf(const ExplorerState& i_state,
                                         const ports::VolumeId i_id) {
  const auto found = std::ranges::find(i_state.volumes, i_id, &VolumeSpec::id);
  return found == i_state.volumes.end() ? nullptr : &*found;
}

const VolumeSpec* ExplorerRows::tickedVolume(const ExplorerState& i_state) {
  // The ticks are in the order of their volumes, so the first and the last
  // tell.
  if (i_state.ticked.empty() ||
      i_state.ticked.begin()->volume != i_state.ticked.rbegin()->volume) {
    return nullptr;
  }
  return volumeOf(i_state, i_state.ticked.begin()->volume);
}

bool ExplorerRows::savable(const ExplorerState& i_state) {
  const VolumeSpec* const volume = tickedVolume(i_state);
  return volume != nullptr && volume->save != SAVE_KIND_NONE;
}

bool ExplorerRows::deletable(const ExplorerState& i_state) {
  const VolumeSpec* const volume = tickedVolume(i_state);
  return volume != nullptr && volume->deletesFiles;
}

std::vector<ports::FileRef> ExplorerRows::filesUnder(
    const ExplorerState& i_state, const FolderRef& i_folder) {
  std::vector<ports::FileRef> files;
  for (const auto& [folder, listing] : i_state.listings) {
    const auto* const done = std::get_if<ListingDone>(&listing);
    if (done == nullptr || folder.volume != i_folder.volume ||
        !within(folder.path, i_folder.path)) {
      continue;
    }
    for (const ExplorerEntry& entry : done->entries) {
      const std::filesystem::path path = folder.path / entry.name;
      if (!entry.folder && !i_state.busy.contains(path)) {
        files.push_back(ports::FileRef{folder.volume, path});
      }
    }
  }
  return files;
}

}  // namespace iv::logcat
