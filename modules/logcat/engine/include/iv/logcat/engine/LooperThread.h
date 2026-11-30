#pragma once

#include <thread>

#include "iv/logcat/engine/Handler.h"
#include "iv/logcat/engine/Looper.h"

namespace iv::logcat {

// A thread that runs a looper, giving its messages to a handler.
class LooperThread {
 public:
  // The looper and the handler must outlive this object.
  LooperThread(Looper& i_looper, Handler& i_handler);
  LooperThread(const LooperThread&) = delete;
  LooperThread& operator=(const LooperThread&) = delete;
  ~LooperThread();

  // Call once.
  void start();

  // Quits the looper and joins the thread. Safe to call again. Must not be
  // called by the handler.
  void shutdown();

 private:
  Looper& m_looper;
  Handler& m_handler;
  std::jthread m_thread;
};

}  // namespace iv::logcat
