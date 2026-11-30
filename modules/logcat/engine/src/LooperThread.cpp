#include "iv/logcat/engine/LooperThread.h"

#include <cassert>

namespace iv::logcat {

LooperThread::LooperThread(Looper& i_looper, Handler& i_handler)
    : m_looper(i_looper), m_handler(i_handler) {}

LooperThread::~LooperThread() { shutdown(); }

void LooperThread::start() {
  assert(!m_thread.joinable());
  m_thread = std::jthread([this] { m_looper.loop(m_handler); });
}

void LooperThread::shutdown() {
  m_looper.quit();
  if (m_thread.joinable()) {
    m_thread.join();
  }
}

}  // namespace iv::logcat
