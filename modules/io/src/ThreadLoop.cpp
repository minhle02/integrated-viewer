#include "iv/io/ThreadLoop.h"

#include <cassert>
#include <utility>

#include "iv/base/Clock.h"

namespace iv::io {

ThreadLoop::ThreadLoop(std::unique_ptr<ports::Reactor> i_reactor,
                       const Executors i_executors)
    : m_reactor(std::move(i_reactor)),
      m_looper(*m_reactor),
      m_router(m_looper, *m_reactor, i_executors) {}

ThreadLoop::~ThreadLoop() { shutdown(); }

void ThreadLoop::start() {
  assert(!m_thread.joinable());
  m_thread = std::jthread([this] { run(); });
}

void ThreadLoop::shutdown() {
  m_quit = true;
  m_looper.quit();  // wakes the reactor
  if (m_thread.joinable()) {
    m_thread.join();
  }
}

void ThreadLoop::run() {
  while (!m_quit) {
    uint32_t handled = 0U;
    while (handled < TURN_MESSAGES && m_looper.loopOnce(m_router)) {
      ++handled;
    }
    if (m_quit) {
      return;
    }
    // A post or a timer that comes after this look wakes the wait at once.
    if (handled == TURN_MESSAGES) {
      m_reactor->wait(base::Clock::now());  // a look, with no sleep
    } else {
      m_reactor->wait(m_looper.nextDue());
    }
  }
}

}  // namespace iv::io
