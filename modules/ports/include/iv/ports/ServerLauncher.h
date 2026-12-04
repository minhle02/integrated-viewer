#pragma once

#include <expected>

#include "iv/base/Error.h"

namespace iv::ports {

// Starts the server that the devices are reached through.
class ServerLauncher {
 public:
  virtual ~ServerLauncher() = default;

  // Returns once the server runs, or says why it cannot be started. It may take
  // seconds.
  virtual std::expected<void, base::Error> startServer() = 0;
};

}  // namespace iv::ports
