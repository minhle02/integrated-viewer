#pragma once

#include <filesystem>
#include <vector>

#include "iv/ports/FileRef.h"

namespace iv::logcat {

// Files of one volume, which are deleted or saved together.
struct VolumeFiles {
  ports::VolumeId volume = ports::VOLUME_ID_FILES;
  std::vector<std::filesystem::path> paths;

  bool operator==(const VolumeFiles&) const = default;
};

}  // namespace iv::logcat
