#include "iv/logcat/app/explorer/ExplorerRows.h"

#include <algorithm>
#include <utility>
#include <variant>

#include "iv/base/PathText.h"

namespace iv::logcat {
namespace {

bool within(const std::filesystem::path& i_path,
            const std::filesystem::path& i_folder) {
  const auto ends = std::ranges::mismatch(i_folder, i_path);
  return ends.in1 == i_folder.end();
}

// Whether files of folders are ticked, and none of a source.
bool onlyFolders(const ExplorerState& i_state) {
  return !i_state.ticked.empty() &&
         ExplorerRows::tickCount(i_state) == i_state.ticked.size();
}

// Whether a root is the one its volume always shows.
bool isFixed(const ExplorerState& i_state, const FolderRef& i_root) {
  const VolumeSpec* const volume =
      ExplorerRows::volumeOf(i_state, i_root.volume);
  return volume != nullptr && volume->root == i_root.path;
}

void addSource(const ExplorerSource& i_source,
               std::vector<ExplorerRow>& o_rows) {
  const SourceEntry& entry = i_source.entry;
  ExplorerRow root;
  root.kind = EXPLORER_ROW_FOLDER;
  root.name = base::PathText::fromUtf8(entry.title);
  root.root = true;
  root.expanded = i_source.expanded;
  root.ticked = i_source.ticked.size() == entry.files.size();
  root.source = entry.id;
  root.download = ExplorerRows::isDownload(entry);
  o_rows.push_back(std::move(root));
  if (!i_source.expanded) {
    return;
  }
  for (size_t index = 0U; index < entry.files.size(); ++index) {
    ExplorerRow row;
    row.kind = EXPLORER_ROW_FILE;
    row.volume = entry.files[index].volume;
    row.path = entry.files[index].path;
    row.name = row.path.filename();
    row.depth = 1U;
    row.ticked = i_source.ticked.contains(index);
    row.source = entry.id;
    row.index = index;
    o_rows.push_back(std::move(row));
  }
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
  bool sourcesAdded = false;
  const auto addSources = [&] {
    if (!std::exchange(sourcesAdded, true)) {
      for (const ExplorerSource& source : i_state.sources) {
        addSource(source, rows);
      }
    }
  };
  for (const FolderRef& root : i_state.roots) {
    if (!isFixed(i_state, root)) {
      addSources();
    }
    // A root is shown by its whole path, so two with one name differ, unless
    // its volume has a name for it.
    const VolumeSpec* const volume = volumeOf(i_state, root.volume);
    const bool named = isFixed(i_state, root) && !volume->label.empty();
    walk.folder(root, named ? std::filesystem::path(volume->label) : root.path,
                0U, true);
  }
  addSources();
  return rows;
}

const ExplorerSource* ExplorerRows::sourceOf(const ExplorerState& i_state,
                                             const uint64_t i_id) {
  const auto found = std::ranges::find_if(
      i_state.sources,
      [i_id](const ExplorerSource& i_one) { return i_one.entry.id == i_id; });
  return found == i_state.sources.end() ? nullptr : &*found;
}

const ExplorerSource* ExplorerRows::tickedSource(const ExplorerState& i_state) {
  const ExplorerSource* only = nullptr;
  for (const ExplorerSource& source : i_state.sources) {
    if (source.ticked.empty()) {
      continue;
    }
    if (only != nullptr) {
      return nullptr;
    }
    only = &source;
  }
  return i_state.ticked.empty() ? only : nullptr;
}

size_t ExplorerRows::tickCount(const ExplorerState& i_state) {
  size_t count = i_state.ticked.size();
  for (const ExplorerSource& source : i_state.sources) {
    count += source.ticked.size();
  }
  return count;
}

bool ExplorerRows::openable(const ExplorerState& i_state) {
  return tickedSource(i_state) != nullptr || onlyFolders(i_state);
}

bool ExplorerRows::isDownload(const SourceEntry& i_source) {
  return !i_source.files.empty() &&
         std::ranges::all_of(i_source.files, [](const ports::FileRef& i_file) {
           return i_file.volume == ports::VOLUME_ID_TEMP;
         });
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
  if (const ExplorerSource* const source = tickedSource(i_state)) {
    return source->entry.canSave;
  }
  const VolumeSpec* const volume = tickedVolume(i_state);
  return onlyFolders(i_state) && volume != nullptr &&
         volume->save != SAVE_KIND_NONE;
}

bool ExplorerRows::deletable(const ExplorerState& i_state) {
  const VolumeSpec* const volume = tickedVolume(i_state);
  return onlyFolders(i_state) && volume != nullptr && volume->deletesFiles;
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
