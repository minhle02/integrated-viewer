#pragma once

namespace iv::base {

// Receives the messages of a Looper, one at a time, on the looper's thread.
template <class Message>
class Handler {
 public:
  virtual ~Handler() = default;

  // A handler reports its own errors: one that escapes ends the program.
  virtual void handle(Message i_message) noexcept = 0;
};

}  // namespace iv::base
