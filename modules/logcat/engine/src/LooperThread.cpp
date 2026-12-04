#include "iv/logcat/engine/LooperThread.h"

#include <cassert>

#include "iv/base/Log.h"

namespace iv::logcat {

LooperThread::LooperThread(Looper& i_looper, Handler& i_handler)
    : m_looper(i_looper), m_handler(i_handler) {}

LooperThread::~LooperThread() { shutdown(); }

void LooperThread::start() {
  assert(!m_thread.joinable());
  m_thread = std::jthread([this] {
    IV_LOG_DEBUG("looper thread starting");
    m_looper.loop(m_handler);
    IV_LOG_DEBUG("looper thread ending");
  });
}

void LooperThread::shutdown() {
  m_looper.quit();
  if (m_thread.joinable()) {
    m_thread.join();
  }
}

}  // namespace iv::logcat
