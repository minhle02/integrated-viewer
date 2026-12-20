#pragma once

#include <expected>
#include <memory>
#include <mutex>

#include "iv/adb/Stream.h"
#include "iv/adb/Transport.h"
#include "iv/base/Error.h"
#include "iv/ports/ServerLauncher.h"

namespace iv::device {

// Opens a connection to the adb server, which it starts if that is allowed and
// it does not run.
class AdbConnect {
 public:
  // i_launcher may be null: nothing is then started. o_startMutex is the one
  // that keeps the server from being started by two threads at once.
  static std::expected<std::unique_ptr<adb::Stream>, base::Error> open(
      adb::Transport& o_transport, ports::ServerLauncher* const i_launcher,
      std::mutex& o_startMutex, const bool i_mayStart);
};

}  // namespace iv::device
