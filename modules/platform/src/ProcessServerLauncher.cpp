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
  ports::Process process;
  process.program = *m_adb;
  process.words = {"start-server"};
  return process;
}

}  // namespace iv::platform
