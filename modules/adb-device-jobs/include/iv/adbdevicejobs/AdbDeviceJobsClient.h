#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "iv/adbdevicejobs/AdbDeviceJobsHub.h"
#include "iv/adbdevicejobs/JobPush.h"
#include "iv/adbdevicejobs/JobStream.h"
#include "iv/base/ByteSource.h"

namespace iv::adbdevicejobs {

// One user of the device jobs, such as the plugins of a window. It posts the
// calls to the hub, and takes the hub's news for its streams, its copies and
// the answers of its commands. No call waits. Any thread may call it.
class AdbDeviceJobsClient {
 public:
  // Joins the hub, which must outlive this object. i_wake is called when an
  // answer or a copy's end waits, on any thread. It must not throw.
  AdbDeviceJobsClient(AdbDeviceJobsHub& o_hub, std::function<void()> i_wake);
  AdbDeviceJobsClient(const AdbDeviceJobsClient&) = delete;
  AdbDeviceJobsClient& operator=(const AdbDeviceJobsClient&) = delete;
  AdbDeviceJobsClient(AdbDeviceJobsClient&&) = delete;
  AdbDeviceJobsClient& operator=(AdbDeviceJobsClient&&) = delete;
  // Leaves the hub, and ends the streams and the copies, as with no device.
  ~AdbDeviceJobsClient();

  // Runs a shell command on the device. Commands run one after the other, in
  // the order given. The output is only logged.
  void shell(const std::string& i_serial, const std::string& i_command);

  // Runs a shell command as shell does, in the same queue, and keeps what it
  // writes. The answer comes from takeShellDone with i_ticket. The command
  // has i_time from the moment it starts to run, and a long output is cut.
  void exec(const std::string& i_serial, const std::string& i_command,
            uint64_t i_ticket, std::chrono::milliseconds i_time);

  // Opens a connection to the device that stays open. What comes goes into
  // i_stream, and what the app sends on it goes to the device. A failure ends
  // the stream.
  void openStream(const std::string& i_serial,
                  const std::shared_ptr<JobStream>& i_stream,
                  const StreamTarget& i_target);

  // Copies the bytes of i_data to i_path on the device, as a file with the
  // permissions i_mode. Copies run one after the other, and each ends i_push.
  void push(const std::string& i_serial, std::shared_ptr<JobPush> i_push,
            std::shared_ptr<const base::ByteSource> i_data,
            const std::string& i_path, uint32_t i_mode);

  // Ends each stream that is open, and each copy, as with no device: the
  // device changed. The shell commands run to their end.
  void endAll();

  // The answers of exec that came, oldest first.
  std::vector<ShellDone> takeShellDone();

 private:
  friend class AdbDeviceJobsHub;

  // The hub's news of this client. On the loop's thread.
  void take(AdbDeviceJobsNews& i_news);

  std::shared_ptr<JobStream> streamOf(uint32_t i_stream);

  AdbDeviceJobsHub& m_hub;
  std::function<void()> m_wake;
  uint32_t m_client = 0U;

  std::mutex m_mutex;  // of what follows
  std::vector<ShellDone> m_done;
  std::map<uint32_t, std::shared_ptr<JobStream>> m_streams;
  std::map<uint32_t, std::shared_ptr<JobPush>> m_copies;
  uint32_t m_nextStream = 1U;
  uint32_t m_nextCopy = 1U;
};

}  // namespace iv::adbdevicejobs
