#pragma once

#include <optional>

#include "iv/logcat/app/files/FilesState.h"
#include "iv/ui/Look.h"

namespace iv::logcat {

// What the dialog keeps from frame to frame.
struct CacheCheckMemory {
  // When the check now under way was first drawn, in ImGui's seconds.
  std::optional<double> since;
};

// "Opening files": shown while the engine checks the caches of the files
// opened, if that takes more than 300 ms, so that a quick check does not
// flash. It has no button, and takes all input while it is there.
class CacheCheckDialog {
 public:
  // Gives the seconds after which to draw again, while the dialog waits to be
  // shown.
  static std::optional<double> draw(const FilesState& i_files,
                                    const ui::Look& i_look,
                                    CacheCheckMemory& o_memory);
};

}  // namespace iv::logcat
