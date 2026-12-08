#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/app/explorer/ExplorerState.h"

namespace iv::logcat {

enum ExplorerRowKind : uint8_t {
  EXPLORER_ROW_FILE = 0,
  EXPLORER_ROW_FOLDER,
  // "n more": entries past the limit, which are not shown.
  EXPLORER_ROW_MORE,
  // A folder that could not be listed.
  EXPLORER_ROW_FAILED,
};

// One line of the tree, as it is drawn.
struct ExplorerRow {
  ExplorerRowKind kind = EXPLORER_ROW_FILE;
  std::filesystem::path path;  // of the node. Of a "more" row, its folder.
  std::filesystem::path name;  // what is shown
  uint32_t depth = 0U;
  bool root = false;
  bool permanent = false;  // a root that cannot be closed
  bool expanded = false;  // a folder, and it is open
  bool loading = false;   // a folder, and it is being listed
  bool busy = false;      // a file in use: it cannot be ticked
  bool ticked = false;    // a folder is ticked when all its listed files are
  bool deletable = false;  // a folder of caches
  uint64_t size = 0U;      // of a file
  size_t hidden = 0U;      // of a "more" row
  std::optional<base::Error> error;  // of a failed row
};

class ExplorerRows {
 public:
  // The lines of the tree that are in sight, from the top: each root, and what
  // is in the folders that are open.
  static std::vector<ExplorerRow> of(const ExplorerState& i_state);

  // Whether Delete may be pressed: files are ticked, and every one of them is a
  // capture, which is a file of the folder of earlier streams.
  static bool deletable(const ExplorerState& i_state);

  // Whether Save may be pressed: the same files as for Delete, those of the
  // folder of earlier streams, and no others.
  static bool savable(const ExplorerState& i_state);

  // The files of a folder that are listed, under it, folders in it included, and not those in use.
  static std::vector<std::filesystem::path> filesUnder(
      const ExplorerState& i_state, const std::filesystem::path& i_folder);
};

}  // namespace iv::logcat
