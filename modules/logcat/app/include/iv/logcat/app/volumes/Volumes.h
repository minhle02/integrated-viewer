#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <optional>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/app/volumes/Listing.h"
#include "iv/logcat/app/volumes/VolumeSpec.h"
#include "iv/ports/FileRef.h"

namespace iv::logcat {

// What can be done with a volume: an empty function is what cannot. Each is
// called on the UI thread, does not wait, and calls its last argument once, on
// the UI thread.
struct VolumeOps {
  using ListDone =
      std::function<void(std::expected<FolderListing, base::Error>)>;
  using CachesRemoved = std::function<void(std::optional<base::Error>)>;
  using FilesRemoved = std::function<void(CaptureDeleteResult)>;
  // The bytes written, or why not.
  using Saved = std::function<void(std::expected<uint64_t, base::Error>)>;

  // Lists a folder. Every volume that is shown can.
  std::function<void(const std::filesystem::path& i_folder, ListDone)> list;
  // Deletes files, and leaves those that are held open.
  std::function<void(const std::vector<std::filesystem::path>& i_files,
                     FilesRemoved)>
      removeFiles;
  // Deletes a folder of caches with all it holds. It deletes nothing that is
  // not named as one, and nothing a window is using.
  std::function<void(const std::filesystem::path& i_folder, CachesRemoved)>
      removeCaches;
  // Writes the content of the files, one after the other, to i_destination:
  // the file the user named, or the name of a download.
  std::function<void(const std::vector<std::filesystem::path>& i_files,
                     const std::filesystem::path& i_destination, Saved)>
      save;
};

// The volumes an app shows: what is known of each, and what does its work.
class Volumes {
 public:
  // Takes a volume, once for each id. i_spec.save must be none just when
  // i_ops.save is empty. What it deletes is read from i_ops.
  void add(VolumeSpec i_spec, VolumeOps i_ops);

  // In the order added, which is the order of their roots.
  const std::vector<VolumeSpec>& specs() const { return m_specs; }

  // All empty for a volume that was not added.
  const VolumeOps& ops(const ports::VolumeId i_volume) const {
    return m_ops.at(i_volume);
  }

 private:
  std::vector<VolumeSpec> m_specs;
  std::array<VolumeOps, ports::VOLUME_ID_MAX> m_ops;
};

}  // namespace iv::logcat
