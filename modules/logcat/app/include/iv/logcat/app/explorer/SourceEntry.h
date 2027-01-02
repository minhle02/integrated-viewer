#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "iv/ports/FileRef.h"

namespace iv::logcat {

// A source of logs that the tree shows, such as one that a plugin added.
struct SourceEntry {
  uint64_t id = 0U;  // no other source gets it
  std::string title;
  std::vector<ports::FileRef> files;  // in time order, oldest first
  bool canSave = false;               // it saves its files: see SaveSource
};

// Some files of a source, in the order to open or save them.
struct SourceFiles {
  uint64_t source = 0U;  // the id of its SourceEntry
  std::vector<ports::FileRef> files;
};

}  // namespace iv::logcat
