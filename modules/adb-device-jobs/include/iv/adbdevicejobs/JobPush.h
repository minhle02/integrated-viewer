#pragma once

#include <cstdint>
#include <mutex>
#include <string>

namespace iv::adbdevicejobs {

enum PushStatus : uint8_t {
  PUSH_STATUS_RUNNING = 0,  // it waits for its turn, or runs
  PUSH_STATUS_OK,
  PUSH_STATUS_NO_DEVICE,  // the device changed, or there was none
  PUSH_STATUS_FAILED,
  PUSH_STATUS_MAX,
};

// The state of a copy of a file to the device, which the hub ends once, and
// the app reads. Any thread may call it.
class JobPush {
 public:
  PushStatus status() const;
  // The device's reason for a failure, such as "Read-only file system".
  std::string message() const;

  // Ends it with i_status, not RUNNING. The first end is kept: a later one
  // does nothing, and gives false.
  bool end(PushStatus i_status, std::string i_message = {});

 private:
  mutable std::mutex m_mutex;
  PushStatus m_status = PUSH_STATUS_RUNNING;
  std::string m_message;
};

}  // namespace iv::adbdevicejobs
