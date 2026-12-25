#pragma once

#include <mutex>

#include "iv/device/DeviceWatchUpdate.h"
#include "iv/io/Reply.h"
#include "iv/ports/Executor.h"
#include "iv/ports/ServerLauncher.h"

namespace iv::device {

// Starts the adb server, which may take seconds, and tells the device watch
// how that ended. A task of the file worker.
class ServerStartTask final : public ports::Task {
 public:
  // The launcher and the mutex must outlive the task.
  ServerStartTask(io::Reply<DeviceWatchMsg> i_reply,
                  ports::ServerLauncher& i_launcher, std::mutex* i_startMutex);

  ports::TaskPriority priority() const override {
    return ports::TASK_PRIORITY_NORMAL;
  }
  void run() noexcept override;

 private:
  io::Reply<DeviceWatchMsg> m_reply;
  ports::ServerLauncher& m_launcher;
  std::mutex* m_startMutex;  // may be null
};

}  // namespace iv::device
