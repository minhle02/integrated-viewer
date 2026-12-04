#pragma once

#include <functional>
#include <mutex>
#include <vector>

#include "iv/logcat/engine/EventSink.h"

namespace iv::logcat {

// Holds events until the app collects them. Any thread may publish and drain.
//
// Of LoadProgress, RowCountChanged, SearchProgress and DeviceList only the
// newest uncollected one is kept. Every other event is kept.
class EventOutbox final : public EventSink {
 public:
  // i_wake is called, on the publishing thread, when an event arrives in an
  // empty outbox. It must not throw.
  explicit EventOutbox(std::function<void()> i_wake);

  void publish(Event i_event) override;

  // Takes the waiting events, oldest first.
  std::vector<Event> drain();

 private:
  std::function<void()> m_wake;
  std::mutex m_mutex;
  std::vector<Event> m_events;
};

}  // namespace iv::logcat
