#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

#include "iv/ports/FileRef.h"

namespace iv::logcat {

// How the files of a volume are saved.
enum SaveKind : uint8_t {
  SAVE_KIND_NONE = 0,  // they are not
  SAVE_KIND_FILE,      // to a file the user names first
  SAVE_KIND_DOWNLOAD,  // as a download, which the browser names and places
  SAVE_KIND_MAX,
};

// What the app knows of a volume, to show it and to decide what is allowed.
struct VolumeSpec {
  ports::VolumeId id = ports::VOLUME_ID_FILES;
  // The one folder that is always shown for the volume, if it has one.
  std::optional<std::filesystem::path> root;
  std::string label;  // what that root is shown as: its path if empty
  // Whether the user can open folders of it, each of which becomes a root.
  bool opensFolders = false;
  SaveKind save = SAVE_KIND_NONE;
  // Set by Volumes, from what the volume can do.
  bool deletesFiles = false;
  bool deletesCaches = false;  // a folder of caches, with all it holds
};

}  // namespace iv::logcat
