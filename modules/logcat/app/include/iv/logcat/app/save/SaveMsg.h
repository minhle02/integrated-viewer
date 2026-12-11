#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <variant>
#include <vector>

#include "iv/base/Error.h"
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
// The note of the last save is no longer wanted.
struct SaveDismissed {};

using SaveMsg = std::variant<SaveStarted, SavePressed, SaveDestinationChosen,
                             SaveFinished, SaveDismissed>;

}  // namespace iv::logcat
