#pragma once

#include <cstdint>
#include <filesystem>
#include <variant>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/app/volumes/VolumeFiles.h"
#include "iv/logcat/app/volumes/VolumeSpec.h"

namespace iv::logcat {

// Nothing is being saved.
struct SaveIdle {};
// The user is naming the file to write.
struct SaveChoosing {
  VolumeFiles files;
};
// The files are being written.
struct SaveWriting {
  VolumeFiles files;
  std::filesystem::path destination;
};
// The last save went well, until the user does something else with the logs.
struct SaveSaved {
  uint64_t bytes = 0U;  // 0 if the size is not known
  std::filesystem::path destination;
};
struct SaveFailed {
  base::Error error;
};
using SavePhase =
    std::variant<SaveIdle, SaveChoosing, SaveWriting, SaveSaved, SaveFailed>;

// Saving logs to a file of the system.
struct SaveState {
  // Set once, as the app starts: the volumes, each of which saves in its own
  // way or not at all.
  std::vector<VolumeSpec> volumes;
  SavePhase phase;
};

}  // namespace iv::logcat
