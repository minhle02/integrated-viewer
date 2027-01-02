#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/base/Clock.h"
#include "iv/ports/Executor.h"
#include "iv/ports/Reactor.h"

namespace iv::io {

// What a feature of the loop asks the router to do. A feature names its
// channels and timers with numbers of its own choice.

// Opens a channel. Opened or Closed comes back.
struct Open {
  uint32_t channel = 0U;
  ports::Endpoint to;
};

// Writes bytes on a channel. Sent comes back when all is written.
struct Send {
  uint32_t channel = 0U;
  std::vector<std::byte> bytes;
};

// The process of a channel sees the end of its input, after the bytes sent
// before.
struct CloseInput {
  uint32_t channel = 0U;
};

// Closes a channel. No event of it comes after this.
struct Close {
  uint32_t channel = 0U;
};

// Stops and starts the bytes that come in, so that a reader that is behind
// does not fill memory.
struct PauseRead {
  uint32_t channel = 0U;
};
struct ResumeRead {
  uint32_t channel = 0U;
};

// Where the channels to the adb server go. See ports::Reactor::useAdb.
struct UseAdb {
  bool remote = false;
};

// The process of a channel serves the remote adb server. See
// ports::Reactor::serveAdbFrom.
struct ServeAdb {
  uint32_t channel = 0U;
};

// The process of a channel serves a ports::HelperService. None: no process
// does. See ports::Reactor::serveFrom.
struct ServeService {
  std::string service;
  std::optional<uint32_t> channel;
};

// TimerFired comes back after the time, unless the timer is cancelled or
// started again first.
struct StartTimer {
  uint32_t timer = 0U;
  base::Clock::duration after{};
};
struct CancelTimer {
  uint32_t timer = 0U;
};

// The executors that a task can go to.
enum ExecutorRole : uint8_t {
  EXECUTOR_ROLE_CPU = 0,  // the pool of threads for work
  EXECUTOR_ROLE_FILE,     // the one thread that waits for files
  EXECUTOR_ROLE_MAX,
};

// Gives a task to an executor. The task posts its one result back through a
// Reply.
struct Submit {
  ExecutorRole on = EXECUTOR_ROLE_CPU;
  std::unique_ptr<ports::Task> task;
};

using Effect = std::variant<Open, Send, CloseInput, Close, PauseRead,
                            ResumeRead, StartTimer, CancelTimer, Submit, UseAdb,
                            ServeAdb, ServeService>;

// The timer that a feature started fired.
struct TimerFired {
  uint32_t timer = 0U;
};

}  // namespace iv::io
