#pragma once

#include <filesystem>
#include <vector>

#include "iv/ports/FileRef.h"

namespace iv::ports {

// For whoever has the paths of one volume, as a file chooser gives them.
class FileRefs {
 public:
  static std::vector<FileRef> of(
      const VolumeId i_volume,
      const std::vector<std::filesystem::path>& i_paths) {
    std::vector<FileRef> files;
    files.reserve(i_paths.size());
    for (const std::filesystem::path& path : i_paths) {
      files.push_back(FileRef{i_volume, path});
    }
    return files;
  }
};

}  // namespace iv::ports
