#include "iv/logcat/app/LoadBar.h"

#include <algorithm>
#include <cstdint>
#include <variant>

namespace iv::logcat {
namespace {

// How much of all the files is loaded, from 0 to 1.
double loaded(const LoadProgress& i_progress) {
  const double file = i_progress.fileSize == 0U
                          ? 0.0
                          : static_cast<double>(i_progress.fileBytesDone) /
                                static_cast<double>(i_progress.fileSize);
  return std::clamp((static_cast<double>(i_progress.fileIndex) + file) /
                        std::max<uint32_t>(1U, i_progress.fileCount),
                    0.0, 1.0);
}

// How much of the lines the log has to check, from 0 to 1.
double checked(const LogBuilding& i_building) {
  if (i_building.linesToCheck == 0U) {
    return 0.0;
  }
  return std::clamp(static_cast<double>(i_building.linesChecked) /
                        static_cast<double>(i_building.linesToCheck),
                    0.0, 1.0);
}

}  // namespace

std::optional<double> LoadBar::done(const AppState& i_state) {
  const bool loading =
      std::holds_alternative<FilesLoading>(i_state.files.phase);
  const std::optional<LogBuilding>& building = i_state.log.building;
  if (!loading) {
    return building ? std::optional(checked(*building)) : std::nullopt;
  }
  const double files =
      i_state.files.progress ? loaded(*i_state.files.progress) : 0.0;
  // The lines to check are those loaded so far: the share of them that is
  // done, of the share of the files they are.
  return building ? files * checked(*building) : files;
}

}  // namespace iv::logcat
