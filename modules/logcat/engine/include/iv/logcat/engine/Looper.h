#pragma once

#include <condition_variable>
#include <deque>
#include <mutex>
#include <optional>

#include "iv/logcat/engine/Handler.h"
#include "iv/logcat/engine/Message.h"

namespace iv::logcat {

// A first-in, first-out queue of messages, and the loop that gives them to a
// handler. Any thread may post and quit; one thread at a time may loop.
class Looper {
 public:
  Looper() = default;
  Looper(const Looper&) = delete;
  Looper& operator=(const Looper&) = delete;

  // After quit, the message is dropped.
  void post(Message i_message);

  // Handles messages, sleeping while there are none, until quit.
  void loop(Handler& i_handler);

  // Handles one waiting message and never sleeps. Returns false if there was
  // none.
  bool loopOnce(Handler& i_handler);

  // Drops the waiting messages and makes loop return once the message being
  // handled is done. A looper cannot be started again.
  void quit();

 private:
  using Messages = std::deque<Message>;

  // The oldest waiting message, if any. The caller holds m_mutex.
  std::optional<Message> takeMessage();

  std::mutex m_mutex;
  std::condition_variable m_wake;
  std::optional<Messages> m_messages{std::in_place};  // empty after quit
};

}  // namespace iv::logcat
