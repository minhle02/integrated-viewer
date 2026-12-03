#pragma once

#include <filesystem>
#include <vector>

#include "iv/logcat/app/log/LogState.h"
#include "iv/ui/Look.h"

namespace iv::logcat {

// The whole of the selected line.
class DetailPanel {
 public:
  // i_files are those open, which a line's file is named from.
  static void draw(const LogState& i_log,
                   const std::vector<std::filesystem::path>& i_files,
                   const ui::Look& i_look);
};

}  // namespace iv::logcat
