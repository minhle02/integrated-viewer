#pragma once

#include <functional>
#include <mutex>
#include <utility>
#include <vector>

namespace iv::io {

// Where the news of a feature waits for the app. The loop puts; the UI thread
// drains. The first put after a drain calls the waker.
template <class Event>
class Outbox {
 public:
  explicit Outbox(std::function<void()> i_wake) : m_wake(std::move(i_wake)) {}
  Outbox(const Outbox&) = delete;
  Outbox& operator=(const Outbox&) = delete;

  void put(Event i_event) {
    bool first = false;
    {
      const std::lock_guard lock(m_mutex);
      first = m_events.empty();
      m_events.push_back(std::move(i_event));
    }
    if (first) {
      m_wake();
    }
  }

  std::vector<Event> drain() {
    const std::lock_guard lock(m_mutex);
    return std::exchange(m_events, {});
  }

 private:
  std::function<void()> m_wake;
  std::mutex m_mutex;
  std::vector<Event> m_events;
};

}  // namespace iv::io
