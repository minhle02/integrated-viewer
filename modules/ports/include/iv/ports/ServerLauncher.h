#pragma once

#include <optional>

#include "iv/ports/Reactor.h"

namespace iv::ports {

// Starts the server that the devices are reached through.
class ServerLauncher {
 public:
  virtual ~ServerLauncher() = default;

  // The program that starts the server, for a process channel of a loop.
  // None: it is not known. It ends once the server runs, with exit code 0.
  virtual std::optional<Process> startCommand() const = 0;
};

}  // namespace iv::ports
