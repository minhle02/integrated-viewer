#pragma once

#include <cassert>
#include <thread>

#include "iv/base/Handler.h"
#include "iv/base/Log.h"
#include "iv/base/Looper.h"

namespace iv::base {

// A thread that runs a looper, giving its messages to a handler.
template <class Message>
class LooperThread {
 public:
  // The looper and the handler must outlive this object.
  LooperThread(Looper<Message>& i_looper, Handler<Message>& i_handler)
      : m_looper(i_looper), m_handler(i_handler) {}
  LooperThread(const LooperThread&) = delete;
  LooperThread& operator=(const LooperThread&) = delete;
  ~LooperThread() { shutdown(); }

  // Call once.
  void start() {
    assert(!m_thread.joinable());
    m_thread = std::jthread([this] {
      IV_LOG_DEBUG("looper thread starting");
      m_looper.loop(m_handler);
      IV_LOG_DEBUG("looper thread ending");
    });
  }

  // Quits the looper and joins the thread. Safe to call again. Must not be
  // called by the handler.
  void shutdown() {
    m_looper.quit();
    if (m_thread.joinable()) {
      m_thread.join();
    }
  }

 private:
  Looper<Message>& m_looper;
  Handler<Message>& m_handler;
  std::jthread m_thread;
};

}  // namespace iv::base
