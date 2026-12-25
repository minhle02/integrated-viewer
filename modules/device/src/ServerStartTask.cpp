#include "ServerStartTask.h"

#include <exception>
#include <optional>
#include <utility>

#include "iv/base/Log.h"

namespace iv::device {

ServerStartTask::ServerStartTask(io::Reply<DeviceWatchMsg> i_reply,
                                 ports::ServerLauncher& i_launcher,
                                 std::mutex* const i_startMutex)
    : m_reply(std::move(i_reply)),
      m_launcher(i_launcher),
      m_startMutex(i_startMutex) {}

void ServerStartTask::run() noexcept {
  try {
    std::optional<base::Error> error;
    try {
      std::unique_lock<std::mutex> lock;
      if (m_startMutex != nullptr) {
        lock = std::unique_lock(*m_startMutex);
      }
      IV_LOG_INFO("starting the adb server");
      if (auto started = m_launcher.startServer(); !started) {
        IV_LOG_WARNING("cannot start the adb server: {}",
                       started.error().message);
        error = std::move(started.error());
      }
    } catch (const std::exception& failure) {
      error = base::Error{base::ERROR_CODE_IO, failure.what()};
    }
    m_reply.post(ServerStarted{std::move(error)});
  } catch (...) {
    std::terminate();
  }
}

}  // namespace iv::device
