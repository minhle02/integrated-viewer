#pragma once

#include <cstdint>

#include "iv/logcat/app/explorer/SourceEntry.h"

namespace iv::logcat {

// What the user does with the sources of the tree: a port. Who adds the sources
// gives it. What a call sends to the app comes later, never within the call.
class SourceActions {
 public:
  SourceActions() = default;
  SourceActions(const SourceActions&) = delete;
  SourceActions& operator=(const SourceActions&) = delete;
  virtual ~SourceActions() = default;

  // Shows these files, with SourceOpened.
  virtual void openFiles(const SourceFiles& i_files) = 0;
  // Saves these files. SourceSaveChanged tells how it goes.
  virtual void saveFiles(const SourceFiles& i_files) = 0;
  // Ends the source, with the files that were downloaded for it.
  virtual void removeSource(uint64_t i_source) = 0;
};

}  // namespace iv::logcat
