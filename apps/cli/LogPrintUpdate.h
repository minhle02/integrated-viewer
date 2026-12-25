#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/adb/StreamUpdate.h"
#include "iv/base/Error.h"
#include "iv/io/Effect.h"
#include "iv/io/Reply.h"
#include "iv/mvu/Step.h"
#include "iv/ports/Reactor.h"

namespace iv::cli {

// The user asks for the log of a device.
struct LogPrintStart {
  std::string serial;
};

using LogPrintMsg = std::variant<ports::IoEvent, io::TimerFired, LogPrintStart>;

// News: bytes of the log came.
struct LogPrintData {
  std::vector<std::byte> bytes;
};

// News: the log ended. No error: the device's side ended it.
struct LogPrintEnd {
  std::optional<base::Error> error;
};

struct LogPrintState {
  io::Reply<LogPrintMsg> self;         // unused: this feature runs no tasks
  std::chrono::milliseconds reply{0};  // how long the server may take
  bool started = false;
  adb::StreamState stream;
};

// Reads the log of one device from the adb server, on one channel of the loop,
// and tells of its bytes and its end as news. It starts once, on LogPrintStart.
class LogPrintUpdate {
 public:
  using State = LogPrintState;
  using Msg = LogPrintMsg;
  using Event = std::variant<LogPrintData, LogPrintEnd>;
  using Out = std::variant<io::Effect, Event>;

  // The channel, and the timer for the server's answer.
  static constexpr uint32_t CHANNEL = 1U;
  static constexpr uint32_t REPLY_TIMER = 1U;

  // i_reply is how long the server may take to open the log.
  static State initial(io::Reply<Msg> i_self,
                       const std::chrono::milliseconds i_reply);

  static mvu::Step<State, Out> apply(State i_state, Msg&& i_msg);
};

}  // namespace iv::cli
