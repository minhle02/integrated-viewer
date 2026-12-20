#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

#include "MirrorContext.h"
#include "ServerLog.h"
#include "iv/base/Error.h"
#include "iv/ports/DeviceChannel.h"
#include "iv/ports/LiveSource.h"
#include "iv/scrcpy/api/MirrorRequest.h"
#include "iv/scrcpy/core/ControlMessage.h"

namespace iv::scrcpy {

// One mirror, from its start to its end, with the three threads that it takes:
// the mirror thread (copies the server, starts it, connects, then reads the
// video), the log thread (reads what the server writes) and the control thread
// (writes the control messages). Its last event is always Stopped.
//
// It starts at once. It waits for the run before it, which is cancelled, so
// that its caller does not wait.
class MirrorRun {
 public:
  // i_before may be null. The context must outlive this object.
  MirrorRun(const MirrorContext& i_context, MirrorRequest i_request,
            std::unique_ptr<MirrorRun> i_before);
  MirrorRun(const MirrorRun&) = delete;
  MirrorRun& operator=(const MirrorRun&) = delete;
  // Stops the run, which sends the messages that wait first, and waits for its
  // threads.
  ~MirrorRun();

  // Ends the run without waiting. A control thread that runs writes the
  // messages that wait first. Any thread may call it.
  void requestStop();

  // Queues a message. Dropped unless the control channel is open.
  void enqueue(ControlMessage i_message);

 private:
  // The whole work of the mirror thread. Returns why it ended, if it was not
  // asked to stop.
  std::optional<base::Error> work();

  std::expected<std::shared_ptr<ports::DeviceChannel>, base::Error>
  connectWithRetry(const std::string& i_socket);

  // Reads the video channel until it ends.
  std::optional<base::Error> readVideo(ports::DeviceChannel& o_video);

  void readLog(const std::shared_ptr<ports::LiveSource>& i_shell);
  void controlLoop();

  // Ends every connection, so that every wait of the threads ends.
  void cancel();
  bool isCancelled();
  bool isAsked();

  // The reason that the server wrote, or i_default.
  std::string reasonOr(const std::string& i_default);

  MirrorContext m_context;
  MirrorRequest m_request;
  std::unique_ptr<MirrorRun> m_before;
  ServerLog m_log;

  std::mutex m_mutex;  // of all below
  std::condition_variable m_changed;
  bool m_cancelled = false;
  bool m_asked = false;  // stopped from outside
  std::shared_ptr<ports::LiveSource> m_shell;
  std::shared_ptr<ports::DeviceChannel> m_video;
  std::shared_ptr<ports::DeviceChannel> m_control;
  std::deque<ControlMessage> m_queue;
  bool m_controlOpen = false;
  bool m_stopRequested = false;

  // The size of the pictures that was told last.
  uint32_t m_width = 0U;
  uint32_t m_height = 0U;

  // Last, so that they end before what they use. The mirror thread starts the
  // other two, so it is the one that ends first.
  std::jthread m_logThread;
  std::jthread m_controlThread;
  std::jthread m_thread;
};

}  // namespace iv::scrcpy
