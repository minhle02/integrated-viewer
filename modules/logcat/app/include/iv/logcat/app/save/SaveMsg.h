#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <variant>
#include <vector>

#include "iv/base/Error.h"

namespace iv::logcat {

// The app learns whether it can save to a file.
struct SaveAvailable {
  bool available = false;
};
// The user asks to save these files, in this order, as one file.
struct SavePressed {
  std::vector<std::filesystem::path> sources;
};
// What the user named. None if the choice was given up.
struct SaveDestinationChosen {
  std::optional<std::filesystem::path> destination;
};
// From the host: the bytes written, or why not.
struct SaveFinished {
  std::expected<uint64_t, base::Error> written;
};
// The note of the last save is no longer wanted.
struct SaveDismissed {};

using SaveMsg = std::variant<SaveAvailable, SavePressed, SaveDestinationChosen,
                             SaveFinished, SaveDismissed>;

}  // namespace iv::logcat
