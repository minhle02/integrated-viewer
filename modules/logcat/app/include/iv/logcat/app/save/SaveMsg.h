#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/app/explorer/SourceEntry.h"
#include "iv/logcat/app/volumes/VolumeFiles.h"
#include "iv/logcat/app/volumes/VolumeSpec.h"

namespace iv::logcat {

// The app has started: how these volumes save is how their files are saved.
struct SaveStarted {
  std::vector<VolumeSpec> volumes;
};
// The user asks to save these files, in this order, as one file.
struct SavePressed {
  VolumeFiles files;
};
// What the user named. None if the choice was given up.
struct SaveDestinationChosen {
  std::optional<std::filesystem::path> destination;
};
// From the volume: the bytes written, or why not.
struct SaveFinished {
  std::expected<uint64_t, base::Error> written;
};
// The user asks to save files of a source, which saves them in its own way.
struct SaveSourcePressed {
  SourceFiles files;
};
// How the save of a source goes: how much is done, from 0 to 1, if it is known.
struct SourceSaving {
  std::optional<double> done;
};
// It went well. The name of the file, if it has one.
struct SourceSaved {
  std::string name;
};
struct SourceNotSaved {
  base::Error why;
};
// The user gave it up.
struct SourceSaveCancelled {};
// From the source that saves.
struct SourceSaveChanged {
  std::variant<SourceSaving, SourceSaved, SourceNotSaved, SourceSaveCancelled>
      to;
};
// The note of the last save is no longer wanted.
struct SaveDismissed {};

using SaveMsg =
    std::variant<SaveStarted, SavePressed, SaveDestinationChosen, SaveFinished,
                 SaveSourcePressed, SourceSaveChanged, SaveDismissed>;

}  // namespace iv::logcat
