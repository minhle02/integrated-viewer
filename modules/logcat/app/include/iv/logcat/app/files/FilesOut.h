#pragma once

#include <variant>
#include <vector>

#include "iv/ports/FileRef.h"

// What the files feature asks of its parent.

namespace iv::logcat {

// Let the user choose files, and send FilesChosen.
struct FilesBrowseWanted {};
// Load these files in place of what is open.
struct FilesOpenWanted {
  std::vector<ports::FileRef> files;  // in time order, oldest first
};
// Close what is open.
struct FilesCloseWanted {};

using FilesOut =
    std::variant<FilesBrowseWanted, FilesOpenWanted, FilesCloseWanted>;

}  // namespace iv::logcat
