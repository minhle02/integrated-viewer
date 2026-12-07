#pragma once

#include <memory>
#include <vector>

#include "iv/ports/CacheStore.h"

namespace iv::logcat {

// The caches of a run's files, one entry per file, empty for a file read as
// text. An entry is set once its file is checked, on the session thread,
// before any block of the file is read from its cache; the readers that share
// it read it after.
using CacheFolders = std::vector<std::shared_ptr<ports::CacheFolder>>;

}  // namespace iv::logcat
