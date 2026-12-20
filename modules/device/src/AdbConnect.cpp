#include "AdbConnect.h"

#include <utility>

#include "iv/base/Log.h"

namespace iv::device {

std::expected<std::unique_ptr<adb::Stream>, base::Error> AdbConnect::open(
    adb::Transport& o_transport, ports::ServerLauncher* const i_launcher,
    std::mutex& o_startMutex, const bool i_mayStart) {
  auto stream = o_transport.open();
  if (stream || !i_mayStart || i_launcher == nullptr) {
    return stream;
  }
  const std::lock_guard lock(o_startMutex);
  // Another thread may have started it while this one waited.
  stream = o_transport.open();
  if (stream) {
    return stream;
  }
  IV_LOG_INFO("starting the adb server");
  if (auto started = i_launcher->startServer(); !started) {
    IV_LOG_WARNING("cannot start the adb server: {}", started.error().message);
    return std::unexpected(std::move(started.error()));
  }
  return o_transport.open();
}

}  // namespace iv::device
