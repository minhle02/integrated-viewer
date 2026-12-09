#include "iv/logcat/app/explorer/ExplorerRows.h"

#include <algorithm>
#include <variant>

namespace iv::logcat {
namespace {

bool within(const std::filesystem::path& i_path,
            const std::filesystem::path& i_folder) {
  const auto ends =
      std::ranges::mismatch(i_folder, i_path);
  return ends.in1 == i_folder.end();
}

struct Walk {
  const ExplorerState& state;
  std::vector<ExplorerRow>& rows;

  void folder(const std::filesystem::path& i_path,
              const std::filesystem::path& i_name, const uint32_t i_depth,
              const bool i_root) const {
    const auto listing = state.listings.find(i_path);
    const bool expanded = state.expanded.contains(i_path);
    const std::vector<std::filesystem::path> files =
        ExplorerRows::filesUnder(state, i_path);
    ExplorerRow row;
    row.kind = EXPLORER_ROW_FOLDER;
    row.path = i_path;
    row.name = i_name;
    row.depth = i_depth;
    row.root = i_root;
    row.permanent = i_root && (state.pastStreaming == i_path ||
                               state.hostFiles == i_path);
    row.expanded = expanded;
    row.loading = listing != state.listings.end() &&
                  std::holds_alternative<ListingLoading>(listing->second);
    row.ticked = !files.empty() && std::ranges::all_of(files, [this](auto& i) {
      return state.ticked.contains(i);
    });
    row.deletable = i_name == cacheFolderName();
    rows.push_back(std::move(row));
    if (!expanded || listing == state.listings.end()) {
      return;
    }
    if (const auto* const failed = std::get_if<ListingFailed>(&listing->second)) {
      ExplorerRow bad;
      bad.kind = EXPLORER_ROW_FAILED;
      bad.path = i_path;
      bad.depth = i_depth + 1U;
      bad.error = failed->error;
      rows.push_back(std::move(bad));
      return;
    }
    if (const auto* const done = std::get_if<ListingDone>(&listing->second)) {
      children(i_path, *done, i_depth + 1U);
    }
  }

  void children(const std::filesystem::path& i_path, const ListingDone& i_done,
                const uint32_t i_depth) const {
    for (const ExplorerEntry& entry : i_done.entries) {
      const std::filesystem::path path = i_path / entry.name;
      if (entry.folder) {
        folder(path, entry.name, i_depth, false);
        continue;
      }
      ExplorerRow row;
      row.kind = EXPLORER_ROW_FILE;
      row.path = path;
      row.name = entry.name;
      row.depth = i_depth;
      row.busy = state.busy.contains(path);
      row.ticked = state.ticked.contains(path);
      row.size = entry.size;
      rows.push_back(std::move(row));
    }
    if (i_done.hidden > 0U) {
      ExplorerRow more;
      more.kind = EXPLORER_ROW_MORE;
      more.path = i_path;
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
  for (const std::filesystem::path& root : i_state.roots) {
    // A root is shown by its whole path, so two with one name differ.
    const bool past = i_state.pastStreaming == root;
    walk.folder(root, past ? std::filesystem::path(PAST_STREAMING_LABEL) : root,
                0U, true);
  }
  return rows;
}

bool ExplorerRows::savable(const ExplorerState& i_state) {
  if (i_state.ticked.empty()) {
    return false;
  }
  // All of one kind: a mix is neither, as no one host has both.
  const bool captures =
      i_state.pastStreaming &&
      std::ranges::all_of(i_state.ticked, [&](const auto& i_file) {
        return i_file.parent_path() == *i_state.pastStreaming;
      });
  const bool hosts =
      i_state.hostFiles &&
      std::ranges::all_of(i_state.ticked, [&](const auto& i_file) {
        return std::ranges::mismatch(*i_state.hostFiles, i_file).in1 ==
               i_state.hostFiles->end();
      });
  return captures || hosts;
}

bool ExplorerRows::deletable(const ExplorerState& i_state) {
  // Only what the app wrote itself: a host's files are the host's.
  return i_state.pastStreaming && !i_state.ticked.empty() &&
         std::ranges::all_of(i_state.ticked, [&](const auto& i_file) {
           return i_file.parent_path() == *i_state.pastStreaming;
         });
}

std::vector<std::filesystem::path> ExplorerRows::filesUnder(
    const ExplorerState& i_state, const std::filesystem::path& i_folder) {
  std::vector<std::filesystem::path> files;
  for (const auto& [path, listing] : i_state.listings) {
    const auto* const done = std::get_if<ListingDone>(&listing);
    if (done == nullptr || !within(path, i_folder)) {
      continue;
    }
    for (const ExplorerEntry& entry : done->entries) {
      if (!entry.folder && !i_state.busy.contains(path / entry.name)) {
        files.push_back(path / entry.name);
      }
    }
  }
  return files;
}

}  // namespace iv::logcat
