#include "iv/platform/ProcessServerLauncher.h"

#include <utility>

namespace iv::platform {

ProcessServerLauncher::ProcessServerLauncher(
    std::optional<std::filesystem::path> i_adb)
    : m_adb(std::move(i_adb)) {}

std::optional<ports::Process> ProcessServerLauncher::startCommand() const {
  if (!m_adb) {
    return std::nullopt;
  }
  return ports::Process{*m_adb, {"start-server"}};
}

}  // namespace iv::platform
