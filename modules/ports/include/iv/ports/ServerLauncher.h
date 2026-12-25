#pragma once

#include <expected>
#include <optional>

#include "iv/base/Error.h"
#include "iv/ports/Reactor.h"

namespace iv::ports {

// Starts the server that the devices are reached through.
class ServerLauncher {
 public:
  virtual ~ServerLauncher() = default;

  // Returns once the server runs, or says why it cannot be started. It may take
  // seconds.
  virtual std::expected<void, base::Error> startServer() = 0;

  // The program that starts the server, for a process channel of a loop.
  // None: it is not known. It ends once the server runs, with exit code 0.
  virtual std::optional<Process> startCommand() const = 0;
};

}  // namespace iv::ports
