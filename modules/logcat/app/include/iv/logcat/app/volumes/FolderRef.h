#pragma once

#include <filesystem>

#include "iv/ports/FileRef.h"

namespace iv::logcat {

// A folder of a volume, for the explorer's tree. The engine is only ever given
// files.
struct FolderRef {
  ports::VolumeId volume = ports::VOLUME_ID_FILES;
  std::filesystem::path path;

  auto operator<=>(const FolderRef&) const = default;
};

}  // namespace iv::logcat
