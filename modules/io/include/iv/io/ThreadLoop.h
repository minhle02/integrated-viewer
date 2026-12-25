#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <thread>

#include "iv/base/Looper.h"
#include "iv/io/DeviceLoop.h"
#include "iv/io/Envelope.h"
#include "iv/io/Router.h"
#include "iv/ports/Reactor.h"

namespace iv::io {

// A device loop on a thread of its own, which sleeps in the reactor's wait.
class ThreadLoop final : public DeviceLoop {
 public:
  // After this many messages in a row, the loop looks at the channels before
  // it takes more, so that a busy queue does not hold back the channels.
  static constexpr uint32_t TURN_MESSAGES = 64U;

  ThreadLoop(std::unique_ptr<ports::Reactor> i_reactor, Executors i_executors);
  // Stops the thread, then closes the router and the reactor.
  ~ThreadLoop() override;
  ThreadLoop(const ThreadLoop&) = delete;
  ThreadLoop& operator=(const ThreadLoop&) = delete;
  ThreadLoop(ThreadLoop&&) = delete;
  ThreadLoop& operator=(ThreadLoop&&) = delete;

  Router& router() override { return m_router; }
  void start() override;
  // Stops the thread. Safe to call again. Not from the loop's thread.
  void shutdown();

 private:
  void run();

  std::unique_ptr<ports::Reactor> m_reactor;
  base::Looper<Envelope> m_looper;
  Router m_router;
  std::atomic<bool> m_quit{false};
  std::jthread m_thread;
};

}  // namespace iv::io
