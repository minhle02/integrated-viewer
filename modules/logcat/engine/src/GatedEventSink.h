#pragma once

#include <utility>

#include "EventSink.h"

namespace iv::logcat {

// Passes events on until it is closed, and drops them after, for a load that
// nobody is waiting for any more.
class GatedEventSink final : public EventSink {
 public:
  // i_events must outlive this object, or at least until it is closed.
  explicit GatedEventSink(EventSink& i_events) : m_events(&i_events) {}

  void publish(Event i_event) override {
    if (m_events != nullptr) {
      m_events->publish(std::move(i_event));
    }
  }

  void close() { m_events = nullptr; }

 private:
  EventSink* m_events;
};

}  // namespace iv::logcat
