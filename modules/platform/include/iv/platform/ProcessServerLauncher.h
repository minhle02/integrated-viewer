#pragma once

#include <chrono>
#include <expected>
#include <filesystem>
#include <optional>

#include "iv/base/Error.h"
#include "iv/ports/ServerLauncher.h"

namespace iv::platform {

// Starts the adb server by running "adb start-server", without a shell. Not for
// the web, and not yet for Windows.
class ProcessServerLauncher final : public ports::ServerLauncher {
 public:
  // i_adb is the adb program, or nothing if none was found. i_patience is how
  // long it may run before it is given up.
  ProcessServerLauncher(std::optional<std::filesystem::path> i_adb,
                        const std::chrono::milliseconds i_patience);

  std::expected<void, base::Error> startServer() override;
  std::optional<ports::Process> startCommand() const override;

 private:
  std::optional<std::filesystem::path> m_adb;
  std::chrono::milliseconds m_patience;
};

}  // namespace iv::platform
