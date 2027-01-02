#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/api/Event.h"
#include "iv/ports/FileRef.h"

namespace iv::logcat {

enum FileStep : uint8_t {
  FILE_STEP_UP = 0,
  FILE_STEP_DOWN,
  FILE_STEP_MAX,
};

// The user asks to choose files.
struct FilesBrowsePressed {};
// What was chosen, in any order. None if the choice was given up.
struct FilesChosen {
  std::vector<ports::FileRef> files;
};
// The user asks to change the order of what is open.
struct FilesArrangePressed {};
// A file being put in order moves one place.
struct FilesMoved {
  size_t index = 0U;
  FileStep step = FILE_STEP_UP;
};
// A file being put in order is left out.
struct FilesRemoved {
  size_t index = 0U;
};
// The files are in order: open them.
struct FilesOpenPressed {};
// Open these, in this order, with no question to the user.
struct FilesGiven {
  std::vector<ports::FileRef> files;  // in time order, oldest first
};
// Forget the files being put in order.
struct FilesCancelPressed {};
// Close what is open.
struct FilesClosePressed {};
// A stream takes the place of what is open.
struct FilesReplaced {};

// From the engine, about the load.
struct FilesCheckProgressed {
  CacheChecking checking;
};
struct FilesChecked {};
struct FilesProgressed {
  LoadProgress progress;
};
struct FilesFinished {};
// Without a file, the load has stopped. With one, it goes on with the others.
struct FilesErrored {
  std::optional<uint32_t> file;
  base::Error error;
};

using FilesMsg =
    std::variant<FilesBrowsePressed, FilesChosen, FilesArrangePressed,
                 FilesMoved, FilesRemoved, FilesOpenPressed, FilesGiven,
                 FilesCancelPressed, FilesClosePressed, FilesProgressed,
                 FilesFinished, FilesErrored, FilesReplaced,
                 FilesCheckProgressed, FilesChecked>;

}  // namespace iv::logcat
