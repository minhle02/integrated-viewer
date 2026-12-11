#pragma once

#include <filesystem>
#include <string>
#include <variant>
#include <vector>

#include "iv/logcat/app/volumes/VolumeFiles.h"

// What the save feature asks of its parent.

namespace iv::logcat {

// Let the user name a file, which starts as this, and send
// SaveDestinationChosen.
struct SaveChooseWanted {
  std::string suggestedName;
};
// Write the files, one after the other, to the destination, and send
// SaveFinished.
struct SaveWriteWanted {
  VolumeFiles files;
  std::filesystem::path destination;
};

using SaveOut = std::variant<SaveChooseWanted, SaveWriteWanted>;

}  // namespace iv::logcat
