#pragma once

#include <filesystem>
#include <optional>

#include "iv/ports/ServerLauncher.h"

namespace iv::platform {

// Names the program that starts the adb server: "adb start-server", run
// without a shell by a process channel of the loop. Not for the web.
class ProcessServerLauncher final : public ports::ServerLauncher {
 public:
  // i_adb is the adb program, or nothing if none was found.
  explicit ProcessServerLauncher(std::optional<std::filesystem::path> i_adb);

  std::optional<ports::Process> startCommand() const override;

 private:
  std::optional<std::filesystem::path> m_adb;
};

}  // namespace iv::platform
