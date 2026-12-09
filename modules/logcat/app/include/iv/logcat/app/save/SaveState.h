#pragma once

#include <cstdint>
#include <filesystem>
#include <variant>
#include <vector>

#include "iv/base/Error.h"

namespace iv::logcat {

// Nothing is being saved.
struct SaveIdle {};
// The user is naming the file to write.
struct SaveChoosing {
  std::vector<std::filesystem::path> sources;
};
// The files are being written.
struct SaveWriting {
  std::vector<std::filesystem::path> sources;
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
  // Set once: whether this app can write a file the user names. Not the web.
  bool available = false;
  SavePhase phase;
};

}  // namespace iv::logcat
