#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <variant>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/api/Event.h"

namespace iv::logcat {

// Nothing is open.
struct FilesClosed {};
// The open files are being read.
struct FilesLoading {};
// The load is over, whether or not every file could be read.
struct FilesLoaded {};
// The load stopped. What was loaded before it did stays.
struct FilesFailed {
  base::Error error;
};
using FilesPhase =
    std::variant<FilesClosed, FilesLoading, FilesLoaded, FilesFailed>;

// A file that could not be read. The load goes on with the others.
struct FileProblem {
  uint32_t file = 0U;  // its place among the open files, from 0
  base::Error error;
};

// The caches of the files opened are being checked, before the load begins.
struct FilesCheck {
  uint32_t fileIndex = 0U;  // the file being checked, from 0
  uint32_t fileCount = 0U;
};

// What is open, and how its load is going.
struct FilesState {
  std::vector<std::filesystem::path> open;  // in the order the engine was given
  // Files being put in order, not opened yet. What is open stays as it is, and
  // goes on loading, until they are.
  std::optional<std::vector<std::filesystem::path>> ordering;
  FilesPhase phase;
  // While loading, until the check of the caches is over.
  std::optional<FilesCheck> checking;
  std::optional<LoadProgress> progress;  // the newest of this load
  std::vector<FileProblem> problems;     // of this load, one per file
};

}  // namespace iv::logcat
