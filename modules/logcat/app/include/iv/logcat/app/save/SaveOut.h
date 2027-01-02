#pragma once

#include <filesystem>
#include <string>
#include <variant>
#include <vector>

#include "iv/logcat/app/explorer/SourceEntry.h"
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

// Let the source save these files, and send SourceSaveChanged as it goes, until
// the save ends.
struct SaveSourceWanted {
  SourceFiles files;
};

using SaveOut =
    std::variant<SaveChooseWanted, SaveWriteWanted, SaveSourceWanted>;

}  // namespace iv::logcat
