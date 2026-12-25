#include "iv/platform/BrowserLoop.h"

#include <emscripten/threading.h>

#include <cassert>

namespace iv::platform {

BrowserLoop::BrowserLoop(const io::Executors i_executors,
                         const BrowserTimes& i_times)
    : m_reactor(i_times),
      m_looper(m_reactor),
      m_router(m_looper, m_reactor, i_executors) {
  assert(emscripten_is_main_runtime_thread());
}

BrowserLoop::~BrowserLoop() { shutdown(); }

void BrowserLoop::start() {
  assert(emscripten_is_main_runtime_thread());
  m_reactor.setPump([this] { run(); });
  m_reactor.wake();  // for what was posted before
}

void BrowserLoop::shutdown() {
  assert(emscripten_is_main_runtime_thread());
  // Drops what waits, so that a run that comes later finds nothing.
  m_looper.quit();
  m_reactor.setPump({});
  m_reactor.wakeAt(std::nullopt);
}

void BrowserLoop::run() {
  const base::Clock::time_point until = base::Clock::now() + TURN;
  while (m_looper.loopOnce(m_router)) {
    if (base::Clock::now() >= until) {
      m_reactor.wake();  // the rest in a later run
      return;
    }
  }
  m_reactor.wakeAt(m_looper.nextDue());
}

}  // namespace iv::platform
