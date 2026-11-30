#pragma once

#include "iv/logcat/engine/Message.h"

namespace iv::logcat {

// Receives the messages of a Looper, one at a time.
class Handler {
 public:
  virtual ~Handler() = default;

  // A handler reports its own errors: one that escapes ends the program.
  virtual void handle(Message i_message) noexcept = 0;
};

}  // namespace iv::logcat
