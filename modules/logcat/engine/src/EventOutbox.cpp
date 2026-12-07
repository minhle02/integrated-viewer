#include "EventOutbox.h"

#include <utility>
#include <variant>

namespace iv::logcat {

EventOutbox::EventOutbox(std::function<void()> i_wake)
    : m_wake(std::move(i_wake)) {}

void EventOutbox::publish(Event i_event) {
  std::unique_lock lock(m_mutex);
  const bool wasEmpty = m_events.empty();
  if (const auto* const progress = std::get_if<PanelProgress>(&i_event)) {
    // A panel's progress replaces that of the same panel, not the other's.
    std::erase_if(m_events, [progress](const Event& i_waiting) {
      const auto* const waiting = std::get_if<PanelProgress>(&i_waiting);
      return waiting != nullptr && waiting->panel == progress->panel;
    });
  } else if (std::holds_alternative<LoadProgress>(i_event) ||
             std::holds_alternative<DeviceList>(i_event)) {
    std::erase_if(m_events, [&i_event](const Event& i_waiting) {
      return i_waiting.index() == i_event.index();
    });
  }
  m_events.push_back(std::move(i_event));
  lock.unlock();

  // Outside the lock, so that i_wake may drain.
  if (wasEmpty) {
    m_wake();
  }
}

std::vector<Event> EventOutbox::drain() {
  const std::lock_guard lock(m_mutex);
  return std::exchange(m_events, {});
}

}  // namespace iv::logcat
