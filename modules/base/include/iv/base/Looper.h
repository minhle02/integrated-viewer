#pragma once

#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>

#include "iv/base/Clock.h"
#include "iv/base/CondVarWaiter.h"
#include "iv/base/Handler.h"
#include "iv/base/TimerKey.h"
#include "iv/base/Waiter.h"

namespace iv::base {

// A first-in, first-out queue of messages, timers that fire as messages, and
// the loop that gives them to a handler. Any thread may post, start or cancel
// a timer, and quit; one thread at a time may loop.
//
// A timer that is due goes before the waiting messages. Timers that are due
// at the same time fire in the order they were started.
template <class Message>
class Looper {
 public:
  // Sleeps on a condition variable of its own.
  Looper()
      : m_ownWaiter(std::make_unique<CondVarWaiter>()),
        m_waiter(*m_ownWaiter) {}

  // Sleeps through the waiter, which must outlive the looper.
  explicit Looper(Waiter& i_waiter) : m_waiter(i_waiter) {}

  Looper(const Looper&) = delete;
  Looper& operator=(const Looper&) = delete;

  // After quit, the message is dropped.
  void post(Message i_message) {
    {
      const std::lock_guard lock(m_mutex);
      if (!m_open) {
        return;
      }
      m_messages.push_back(std::move(i_message));
    }
    m_waiter.wake();
  }

  // The message comes to the handler after the given time, unless the timer
  // is cancelled first. A timer with the same key is cancelled. After quit,
  // the message is dropped.
  void startTimer(const TimerKey i_key, const Clock::duration i_after,
                  Message i_message) {
    const Clock::time_point due = Clock::now() + i_after;
    std::optional<Message> replaced;  // destroyed outside the lock
    {
      const std::lock_guard lock(m_mutex);
      if (!m_open) {
        return;
      }
      replaced = takeTimer(i_key);
      m_timers.push_back(Timer{i_key, due, m_nextOrder, std::move(i_message)});
      ++m_nextOrder;
    }
    m_waiter.wake();
  }

  // Nothing happens if no timer has the key.
  void cancelTimer(const TimerKey i_key) {
    std::optional<Message> cancelled;  // destroyed outside the lock
    const std::lock_guard lock(m_mutex);
    cancelled = takeTimer(i_key);
  }

  // Handles messages and timers, sleeping while there are none, until quit.
  void loop(Handler<Message>& i_handler) {
    while (true) {
      Turn turn = nextTurn();
      if (turn.quit) {
        return;
      }
      if (turn.message) {
        i_handler.handle(std::move(*turn.message));
      } else {
        m_waiter.wait(turn.deadline);
      }
    }
  }

  // Handles one message or one timer that is due, and never sleeps. Returns
  // false if there was none.
  bool loopOnce(Handler<Message>& i_handler) {
    Turn turn = nextTurn();
    if (!turn.message) {
      return false;
    }
    i_handler.handle(std::move(*turn.message));
    return true;
  }

  // When the next timer is due, if there is one. For a loop that sleeps
  // outside the looper, as on the web.
  std::optional<Clock::time_point> nextDue() {
    const std::lock_guard lock(m_mutex);
    return earliestDue();
  }

  // Drops the waiting messages and timers, and makes loop return once the
  // message being handled is done. A looper cannot be started again.
  void quit() {
    std::deque<Message> messages;  // destroyed outside the lock
    std::vector<Timer> timers;
    {
      const std::lock_guard lock(m_mutex);
      m_open = false;
      messages.swap(m_messages);
      timers.swap(m_timers);
    }
    m_waiter.wake();
  }

 private:
  struct Timer {
    TimerKey key;
    Clock::time_point due;
    uint64_t order = 0U;  // the order of the starts
    Message message;
  };

  // What the loop does next.
  struct Turn {
    bool quit = false;
    std::optional<Message> message;
    std::optional<Clock::time_point> deadline;  // to sleep until, if no message
  };

  Turn nextTurn() {
    const Clock::time_point now = Clock::now();
    Turn turn;
    const std::lock_guard lock(m_mutex);
    if (!m_open) {
      turn.quit = true;
      return turn;
    }
    const size_t first = firstTimer();
    if (first < m_timers.size() && m_timers[first].due <= now) {
      turn.message.emplace(std::move(m_timers[first].message));
      m_timers.erase(m_timers.begin() + static_cast<std::ptrdiff_t>(first));
      return turn;
    }
    if (!m_messages.empty()) {
      turn.message.emplace(std::move(m_messages.front()));
      m_messages.pop_front();
      return turn;
    }
    turn.deadline = earliestDue();
    return turn;
  }

  // The index of the timer that fires first, or the count of timers if there
  // are none. The caller holds m_mutex.
  size_t firstTimer() const {
    size_t first = m_timers.size();
    for (size_t index = 0U; index < m_timers.size(); ++index) {
      if (first == m_timers.size() ||
          isBefore(m_timers[index], m_timers[first])) {
        first = index;
      }
    }
    return first;
  }

  // The caller holds m_mutex.
  std::optional<Clock::time_point> earliestDue() const {
    const size_t first = firstTimer();
    if (first == m_timers.size()) {
      return std::nullopt;
    }
    return m_timers[first].due;
  }

  // Removes the timer with the key, and gives its message. The caller holds
  // m_mutex.
  std::optional<Message> takeTimer(const TimerKey i_key) {
    for (size_t index = 0U; index < m_timers.size(); ++index) {
      const TimerKey key = m_timers[index].key;
      if (key.owner == i_key.owner && key.local == i_key.local) {
        std::optional<Message> message(std::move(m_timers[index].message));
        m_timers.erase(m_timers.begin() + static_cast<std::ptrdiff_t>(index));
        return message;
      }
    }
    return std::nullopt;
  }

  static bool isBefore(const Timer& i_one, const Timer& i_other) {
    if (i_one.due != i_other.due) {
      return i_one.due < i_other.due;
    }
    return i_one.order < i_other.order;
  }

  std::unique_ptr<CondVarWaiter>
      m_ownWaiter;  // made before m_waiter refers to it
  Waiter& m_waiter;
  std::mutex m_mutex;
  bool m_open = true;  // false after quit
  std::deque<Message> m_messages;
  std::vector<Timer> m_timers;  // few, so a list is enough
  uint64_t m_nextOrder = 0U;
};

}  // namespace iv::base
