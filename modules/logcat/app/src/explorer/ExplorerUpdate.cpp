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

// What the listing of its folder says of a file or a folder.
const ExplorerEntry* entryOf(const ExplorerState& i_state,
                             const ports::VolumeId i_volume,
                             const std::filesystem::path& i_path) {
  const auto listing =
      i_state.listings.find(FolderRef{i_volume, i_path.parent_path()});
  if (listing == i_state.listings.end()) {
    return nullptr;
  }
  const auto* const done = std::get_if<ListingDone>(&listing->second);
  if (done == nullptr) {
    return nullptr;
  }
  const auto found =
      std::ranges::find(done->entries, i_path.filename(), &ExplorerEntry::name);
  return found == done->entries.end() ? nullptr : &*found;
}

bool isRoot(const ExplorerState& i_state, const FolderRef& i_folder) {
  return std::ranges::contains(i_state.roots, i_folder);
}

// A root, or a folder that its parent lists.
bool isFolder(const ExplorerState& i_state, const FolderRef& i_folder) {
  if (isRoot(i_state, i_folder)) {
    return true;
  }
  const ExplorerEntry* const entry =
      entryOf(i_state, i_folder.volume, i_folder.path);
  return entry != nullptr && entry->folder;
}

bool isFile(const ExplorerState& i_state, const ports::FileRef& i_file) {
  const ExplorerEntry* const entry =
      entryOf(i_state, i_file.volume, i_file.path);
  return entry != nullptr && !entry->folder;
}

// Forgets a folder and all that is under it.
void forget(ExplorerState& o_state, const FolderRef& i_folder) {
  const auto under = [&i_folder](const ports::VolumeId i_volume,
                                 const std::filesystem::path& i_path) {
    return i_volume == i_folder.volume && within(i_path, i_folder.path);
  };
  std::erase_if(o_state.listings, [&](const auto& i_one) {
    return under(i_one.first.volume, i_one.first.path);
  });
  std::erase_if(o_state.expanded, [&](const FolderRef& i_one) {
    return under(i_one.volume, i_one.path);
  });
  std::erase_if(o_state.ticked, [&](const ports::FileRef& i_one) {
    return under(i_one.volume, i_one.path);
  });
}

void list(ExplorerState& o_state, const FolderRef& i_folder, Outs& o_out) {
  o_state.listings[i_folder] = ListingLoading{};
  o_out.emplace_back(FolderListWanted{i_folder});
}

ExplorerSource* sourceAt(ExplorerState& o_state, const uint64_t i_id) {
  const auto found = std::ranges::find_if(
      o_state.sources,
      [i_id](const ExplorerSource& i_one) { return i_one.entry.id == i_id; });
  return found == o_state.sources.end() ? nullptr : &*found;
}

// In the order of the source, which is the order of the log.
SourceFiles tickedFiles(const ExplorerSource& i_source) {
  SourceFiles ticked{i_source.entry.id, {}};
  for (const size_t index : i_source.ticked) {
    ticked.files.push_back(i_source.entry.files.at(index));
  }
  return ticked;
}

// One function for each message. A message without one stops the build.

void on(const ExplorerStarted& i_msg, ExplorerState& o_state, Outs&) {
  if (!o_state.volumes.empty()) {
    return;
  }
  o_state.volumes = i_msg.volumes;
  // The folder a volume has is a root that is there from the start, before
  // those the user opens.
  size_t at = 0U;
  for (VolumeSpec& volume : o_state.volumes) {
    if (!volume.root) {
      continue;
    }
    volume.root = plain(*volume.root);
    o_state.roots.insert(
        o_state.roots.begin() + static_cast<std::ptrdiff_t>(at++),
        FolderRef{volume.id, *volume.root});
  }
}

void on(const FolderPressed&, ExplorerState const& i_state, Outs& o_out) {
  if (ExplorerRows::canOpenFolders(i_state)) {
    o_out.emplace_back(FolderChoiceWanted{});
  }
}

void on(const FolderChosen& i_msg, ExplorerState& o_state, Outs& o_out) {
  const auto volume =
      std::ranges::find_if(o_state.volumes, &VolumeSpec::opensFolders);
  if (!i_msg.path || i_msg.path->empty() || volume == o_state.volumes.end()) {
    return;
  }
  const FolderRef root{volume->id, plain(*i_msg.path)};
  // One folder is one root, whichever volume shows it.
  if (std::ranges::contains(o_state.roots, root.path, &FolderRef::path)) {
    return;
  }
  o_state.roots.push_back(root);
  o_state.expanded.insert(root);
  list(o_state, root, o_out);
}

void on(const FoldersDropped& i_msg, ExplorerState& o_state, Outs& o_out) {
  if (i_msg.paths.empty()) {
    return;
  }
  if (!ExplorerRows::canOpenFolders(o_state)) {
    o_state.problem = base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                                  "Folders cannot be opened here. Drop the "
                                  "files in the folder instead."};
    return;
  }
  for (const std::filesystem::path& path : i_msg.paths) {
    on(FolderChosen{path}, o_state, o_out);
  }
}

void on(const RootRemoved& i_msg, ExplorerState& o_state, Outs&) {
  const VolumeSpec* const volume =
      ExplorerRows::volumeOf(o_state, i_msg.folder.volume);
  if (!isRoot(o_state, i_msg.folder) ||
      (volume != nullptr && volume->root == i_msg.folder.path)) {
    return;
  }
  std::erase(o_state.roots, i_msg.folder);
  forget(o_state, i_msg.folder);
  if (o_state.deleting && !o_state.deleting->started &&
      o_state.deleting->folder.volume == i_msg.folder.volume &&
      within(o_state.deleting->folder.path, i_msg.folder.path)) {
    o_state.deleting.reset();
  }
}

void on(const FolderToggled& i_msg, ExplorerState& o_state, Outs& o_out) {
  if (!isFolder(o_state, i_msg.folder)) {
    return;
  }
  if (o_state.expanded.erase(i_msg.folder) > 0U) {
    return;
  }
  o_state.expanded.insert(i_msg.folder);
  if (!o_state.listings.contains(i_msg.folder)) {
    list(o_state, i_msg.folder, o_out);
  }
}

void on(const FileTicked& i_msg, ExplorerState& o_state, Outs&) {
  if (!isFile(o_state, i_msg.file) || o_state.busy.contains(i_msg.file.path)) {
    return;
  }
  if (o_state.ticked.erase(i_msg.file) == 0U) {
    o_state.ticked.insert(i_msg.file);
  }
}

void on(const FolderTicked& i_msg, ExplorerState& o_state, Outs&) {
  const std::vector<ports::FileRef> files =
      ExplorerRows::filesUnder(o_state, i_msg.folder);
  const bool all = std::ranges::all_of(files, [&](const auto& i_file) {
    return o_state.ticked.contains(i_file);
  });
  for (const ports::FileRef& file : files) {
    if (all) {
      o_state.ticked.erase(file);
    } else {
      o_state.ticked.insert(file);
    }
  }
}

// By file name as written, then by path: as the files are put in order to be
// opened.
void on(const SaveTickedPressed&, ExplorerState& o_state, Outs& o_out) {
  if (!ExplorerRows::savable(o_state)) {
    return;
  }
  if (const ExplorerSource* const source =
          ExplorerRows::tickedSource(o_state)) {
    o_out.emplace_back(SourceSaveWanted{tickedFiles(*source)});
    return;
  }
  // All of one volume, or it is not savable.
  VolumeFiles files{o_state.ticked.begin()->volume, {}};
  for (const ports::FileRef& file : o_state.ticked) {
    files.paths.push_back(file.path);
  }
  std::ranges::sort(files.paths, [](const std::filesystem::path& i_left,
                                    const std::filesystem::path& i_right) {
    return std::pair(i_left.filename(), i_left) <
           std::pair(i_right.filename(), i_right);
  });
  o_out.emplace_back(ExplorerSaveWanted{std::move(files)});
}

void on(const FileOpened& i_msg, ExplorerState const& i_state, Outs& o_out) {
  if (isFile(i_state, i_msg.file)) {
    o_out.emplace_back(ExplorerOpenWanted{{i_msg.file}});
  }
}

void on(const Refreshed& i_msg, ExplorerState& o_state, Outs& o_out) {
  if (isFolder(o_state, i_msg.folder)) {
    list(o_state, i_msg.folder, o_out);
  }
}

void on(const OpenPressed&, ExplorerState& o_state, Outs& o_out) {
  if (!ExplorerRows::openable(o_state)) {
    return;
  }
  if (const ExplorerSource* const source =
          ExplorerRows::tickedSource(o_state)) {
    o_out.emplace_back(SourceOpenWanted{tickedFiles(*source)});
    sourceAt(o_state, source->entry.id)->ticked.clear();
    return;
  }
  o_out.emplace_back(
      ExplorerOpenWanted{{o_state.ticked.begin(), o_state.ticked.end()}});
  o_state.ticked.clear();
}

// Folders first, then by name as written.
void sortEntries(std::vector<ExplorerEntry>& o_entries) {
  std::ranges::sort(
      o_entries, [](const ExplorerEntry& i_left, const ExplorerEntry& i_right) {
        if (i_left.folder != i_right.folder) {
          return i_left.folder;
        }
        return i_left.name < i_right.name;
      });
}

void on(const FolderListed& i_msg, ExplorerState& o_state, Outs&) {
  const auto listing = o_state.listings.find(i_msg.folder);
  // Left over from a folder that was forgotten, or asked for again.
  if (listing == o_state.listings.end() ||
      !std::holds_alternative<ListingLoading>(listing->second)) {
    return;
  }
  if (!i_msg.listing) {
    listing->second = ListingFailed{i_msg.listing.error()};
    return;
  }
  ListingDone done{i_msg.listing->entries, 0U};
  sortEntries(done.entries);
  if (done.entries.size() > EXPLORER_ENTRY_LIMIT) {
    done.hidden = done.entries.size() - EXPLORER_ENTRY_LIMIT;
    done.entries.resize(EXPLORER_ENTRY_LIMIT);
  }
  // A file that is gone cannot stay ticked.
  std::erase_if(o_state.ticked, [&](const ports::FileRef& i_file) {
    return i_file.volume == i_msg.folder.volume &&
           i_file.path.parent_path() == i_msg.folder.path &&
           !std::ranges::contains(done.entries, i_file.path.filename(),
                                  &ExplorerEntry::name);
  });
  listing->second = std::move(done);
}

void on(const CacheDeletePressed& i_msg, ExplorerState& o_state, Outs&) {
  const VolumeSpec* const volume =
      ExplorerRows::volumeOf(o_state, i_msg.folder.volume);
  if (o_state.deleting || o_state.deletingCaptures || o_state.deletingSource ||
      volume == nullptr || !volume->deletesCaches ||
      i_msg.folder.path.filename() != cacheFolderName() ||
      !isFolder(o_state, i_msg.folder)) {
    return;
  }
  o_state.problem.reset();
  o_state.deleting = CacheDelete{i_msg.folder, false};
}

void on(const CacheDeleteConfirmed&, ExplorerState& o_state, Outs& o_out) {
  if (!o_state.deleting || o_state.deleting->started) {
    return;
  }
  o_state.deleting->started = true;
  o_out.emplace_back(CacheDeleteWanted{o_state.deleting->folder});
}

void on(const CacheDeleteCancelled&, ExplorerState& o_state, Outs&) {
  if (o_state.deleting && !o_state.deleting->started) {
    o_state.deleting.reset();
  }
}

void on(const CacheDeleted& i_msg, ExplorerState& o_state, Outs& o_out) {
  if (!o_state.deleting || !o_state.deleting->started ||
      o_state.deleting->folder != i_msg.folder) {
    return;
  }
  o_state.deleting.reset();
  if (i_msg.error) {
    o_state.problem = i_msg.error;
    return;
  }
  const bool root = isRoot(o_state, i_msg.folder);
  forget(o_state, i_msg.folder);
  if (root) {
    std::erase(o_state.roots, i_msg.folder);
    return;
  }
  // The folder it was in has one entry less.
  const FolderRef parent{i_msg.folder.volume, i_msg.folder.path.parent_path()};
  if (o_state.listings.contains(parent)) {
    list(o_state, parent, o_out);
  }
}

void on(const ExplorerProblemDismissed&, ExplorerState& o_state, Outs&) {
  o_state.problem.reset();
}

// What the listing of its folder says of a file's size.
uint64_t sizeOf(const ExplorerState& i_state, const ports::VolumeId i_volume,
                const std::filesystem::path& i_file) {
  const ExplorerEntry* const entry = entryOf(i_state, i_volume, i_file);
  return entry == nullptr ? 0U : entry->size;
}

void on(const DeletePressed&, ExplorerState& o_state, Outs&) {
  if (o_state.deleting || o_state.deletingCaptures || o_state.deletingSource ||
      !ExplorerRows::deletable(o_state)) {
    return;
  }
  // All of one volume, or it is not deletable.
  CaptureDelete asked;
  asked.files.volume = o_state.ticked.begin()->volume;
  for (const ports::FileRef& file : o_state.ticked) {
    asked.files.paths.push_back(file.path);
    asked.bytes += sizeOf(o_state, file.volume, file.path);
  }
  o_state.problem.reset();
  o_state.deletingCaptures = std::move(asked);
}

void on(const CapturesDeleteConfirmed&, ExplorerState& o_state, Outs& o_out) {
  if (!o_state.deletingCaptures || o_state.deletingCaptures->started) {
    return;
  }
  o_state.deletingCaptures->started = true;
  o_out.emplace_back(CapturesDeleteWanted{o_state.deletingCaptures->files});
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
  const ports::VolumeId volume = o_state.deletingCaptures->files.volume;
  o_state.deletingCaptures.reset();
  for (const std::filesystem::path& path : i_msg.result.removed) {
    o_state.ticked.erase(ports::FileRef{volume, path});
  }
  if (i_msg.result.error) {
    o_state.problem = i_msg.result.error;
  } else if (i_msg.result.kept > 0U) {
    o_state.problem = base::Error{
        base::ERROR_CODE_IO,
        std::format("{} kept: in use by another window.", i_msg.result.kept)};
  }
  // The folder of the volume has fewer files now.
  const VolumeSpec* const spec = ExplorerRows::volumeOf(o_state, volume);
  if (spec != nullptr && spec->root) {
    const FolderRef root{volume, *spec->root};
    if (o_state.listings.contains(root)) {
      list(o_state, root, o_out);
    }
  }
}

void on(const ExplorerBusyChanged& i_msg, ExplorerState& o_state, Outs&) {
  o_state.busy = i_msg.busy;
  o_state.viewed = i_msg.viewed;
  std::erase_if(o_state.ticked, [&](const ports::FileRef& i_file) {
    return o_state.busy.contains(i_file.path);
  });
  // What is asked about, and not yet confirmed, leaves out what is in use now.
  if (o_state.deletingCaptures && !o_state.deletingCaptures->started) {
    CaptureDelete& asked = *o_state.deletingCaptures;
    std::erase_if(asked.files.paths, [&](const std::filesystem::path& i_path) {
      if (!o_state.busy.contains(i_path)) {
        return false;
      }
      asked.bytes -=
          std::min(asked.bytes, sizeOf(o_state, asked.files.volume, i_path));
      return true;
    });
    if (asked.files.paths.empty()) {
      o_state.deletingCaptures.reset();
    }
  }
}

// A source keeps its files, so its ticks stay right.
void on(const SourcesListed& i_msg, ExplorerState& o_state, Outs&) {
  std::vector<ExplorerSource> now;
  for (const SourceEntry& entry : i_msg.sources) {
    const ExplorerSource* const old = sourceAt(o_state, entry.id);
    now.push_back(old != nullptr ? *old : ExplorerSource{.entry = entry});
  }
  o_state.sources = std::move(now);
  if (o_state.deletingSource &&
      sourceAt(o_state, *o_state.deletingSource) == nullptr) {
    o_state.deletingSource.reset();
  }
}

void on(const SourceToggled& i_msg, ExplorerState& o_state, Outs&) {
  if (ExplorerSource* const source = sourceAt(o_state, i_msg.source)) {
    source->expanded = !source->expanded;
  }
}

void on(const SourceTicked& i_msg, ExplorerState& o_state, Outs&) {
  ExplorerSource* const source = sourceAt(o_state, i_msg.source);
  if (source == nullptr) {
    return;
  }
  const size_t count = source->entry.files.size();
  const bool all = source->ticked.size() == count;
  source->ticked.clear();
  for (size_t index = 0U; !all && index < count; ++index) {
    source->ticked.insert(index);
  }
}

void on(const SourceFileTicked& i_msg, ExplorerState& o_state, Outs&) {
  ExplorerSource* const source = sourceAt(o_state, i_msg.file.source);
  const size_t index = i_msg.file.index;
  if (source != nullptr && index < source->entry.files.size() &&
      source->ticked.erase(index) == 0U) {
    source->ticked.insert(index);
  }
}

void on(const SourceFileOpened& i_msg, ExplorerState& o_state, Outs& o_out) {
  const ExplorerSource* const source = sourceAt(o_state, i_msg.file.source);
  if (source != nullptr && i_msg.file.index < source->entry.files.size()) {
    o_out.emplace_back(SourceOpenWanted{
        {source->entry.id, {source->entry.files[i_msg.file.index]}}});
  }
}

void on(const SourceOpenPressed& i_msg, ExplorerState& o_state, Outs& o_out) {
  if (const ExplorerSource* const source = sourceAt(o_state, i_msg.source)) {
    o_out.emplace_back(
        SourceOpenWanted{{source->entry.id, source->entry.files}});
  }
}

void on(const SourceRemovePressed& i_msg, ExplorerState& o_state, Outs& o_out) {
  const ExplorerSource* const source = sourceAt(o_state, i_msg.source);
  if (source == nullptr || o_state.deleting || o_state.deletingCaptures) {
    return;
  }
  o_state.problem.reset();
  if (ExplorerRows::isDownload(source->entry)) {
    o_state.deletingSource = i_msg.source;
  } else {
    o_out.emplace_back(SourceRemoveWanted{i_msg.source});
  }
}

void on(const SourceDeleteConfirmed&, ExplorerState& o_state, Outs& o_out) {
  if (const auto source = std::exchange(o_state.deletingSource, std::nullopt)) {
    o_out.emplace_back(SourceRemoveWanted{*source});
  }
}

void on(const SourceDeleteCancelled&, ExplorerState& o_state, Outs&) {
  o_state.deletingSource.reset();
}

void on(const SourceDeleteFailed& i_msg, ExplorerState& o_state, Outs&) {
  o_state.problem = i_msg.why;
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
