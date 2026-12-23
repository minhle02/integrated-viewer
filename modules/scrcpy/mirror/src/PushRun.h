#pragma once

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <stop_token>
#include <string>
#include <thread>

#include "MirrorContext.h"
#include "iv/base/ByteSource.h"
#include "iv/scrcpy/api/MirrorPush.h"

namespace iv::scrcpy {

// The copies of files to a device, one after the other, on a thread of its
// own that starts at the first copy.
//
// The end of a copy that runs takes effect at its next piece of 64 KB: the
// device link then reads no more bytes, and stops.
class PushRun {
 public:
  explicit PushRun(const MirrorContext& i_context);
  PushRun(const PushRun&) = delete;
  PushRun& operator=(const PushRun&) = delete;
  // Ends each copy as with no device, and waits for the thread.
  ~PushRun();

  void add(std::string i_serial, std::shared_ptr<MirrorPush> i_push,
           std::shared_ptr<const base::ByteSource> i_data, std::string i_path,
           uint32_t i_mode);
  // Ends each copy that waits or runs, as with no device. Does not wait.
  void endAll();

 private:
  struct Copy {
    std::string serial;
    std::shared_ptr<MirrorPush> push;
    std::shared_ptr<const base::ByteSource> data;
    std::string path;
    uint32_t mode = 0U;
  };

  void work(const std::stop_token& i_stop);
  void run(const Copy& i_copy);

  MirrorContext m_context;
  std::mutex m_mutex;
  std::condition_variable_any m_changed;
  std::deque<Copy> m_waiting;
  std::shared_ptr<MirrorPush> m_running;

  // Last, so that it ends before what it uses.
  std::jthread m_thread;
};

}  // namespace iv::scrcpy
