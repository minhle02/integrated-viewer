#pragma once

#include <filesystem>
#include <span>

#include "iv/logcat/app/log/LogState.h"
#include "iv/ui/Look.h"

namespace iv::logcat {

// The whole of the selected line.
class DetailPanel {
 public:
  // i_files are those open, or the stream's, which a line's file is named
  // from.
  static void draw(const LogState& i_log,
                   const std::span<const std::filesystem::path> i_files,
                   const ui::Look& i_look);
};

}  // namespace iv::logcat
