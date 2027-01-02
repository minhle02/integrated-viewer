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
  ports::VolumeId volume = ports::VOLUME_ID_FILES;
  std::filesystem::path path;  // of the node. Of a "more" row, its folder.
  std::filesystem::path name;  // what is shown
  uint32_t depth = 0U;
  bool root = false;
  bool permanent = false;  // a root that cannot be closed
  bool expanded = false;   // a folder, and it is open
  bool loading = false;    // a folder, and it is being listed
  bool busy = false;       // a file in use: it cannot be ticked
  bool ticked = false;     // a folder is ticked when all its listed files are
  bool deletable = false;  // a folder of caches
  uint64_t size = 0U;      // of a file
  size_t hidden = 0U;      // of a "more" row
  std::optional<base::Error> error;  // of a failed row
  std::optional<uint64_t> source;    // of the row of a source, or of its file
  size_t index = 0U;                 // of a file of a source: its place
  bool download = false;             // a source that is a download
};

class ExplorerRows {
 public:
  // The lines of the tree that are in sight, from the top: each root, and what
  // is in the folders that are open.
  static std::vector<ExplorerRow> of(const ExplorerState& i_state);

  // Whether a folder can be opened: a volume takes the folders the user
  // chooses.
  static bool canOpenFolders(const ExplorerState& i_state);

  // The volume of that id, if the tree shows it, or null.
  static const VolumeSpec* volumeOf(const ExplorerState& i_state,
                                    const ports::VolumeId i_id);

  // The one volume of all the ticked files, if there are some and they are of
  // one, or null.
  static const VolumeSpec* tickedVolume(const ExplorerState& i_state);

  // The source of that id, or null.
  static const ExplorerSource* sourceOf(const ExplorerState& i_state,
                                        uint64_t i_id);

  // The one source with ticked files, if nothing else is ticked, or null.
  static const ExplorerSource* tickedSource(const ExplorerState& i_state);

  // How many files are ticked, in folders and sources.
  static size_t tickCount(const ExplorerState& i_state);

  // Whether Open may be pressed: files are ticked, of folders or of one source.
  static bool openable(const ExplorerState& i_state);

  // Whether the files of a source were downloaded for it. They are deleted with
  // it.
  static bool isDownload(const SourceEntry& i_source);

  // Whether Delete may be pressed: files are ticked, of a volume that deletes
  // them. A capture that the log shows may be deleted too: the log is closed
  // first.
  static bool deletable(const ExplorerState& i_state);

  // Whether Save may be pressed: files are ticked, of a volume or of a source
  // that saves them.
  // One that the log shows may be saved.
  static bool savable(const ExplorerState& i_state);

  // The files of a folder that are listed, under it, folders in it included,
  // and not those in use.
  static std::vector<ports::FileRef> filesUnder(const ExplorerState& i_state,
                                                const FolderRef& i_folder);
};

}  // namespace iv::logcat
