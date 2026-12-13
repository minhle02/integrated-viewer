#include "iv/host/ProgressPacer.h"

#include <algorithm>
#include <utility>
#include <variant>

namespace iv::host {
namespace {

bool isProgress(const logcat::Event& i_event) {
  return std::holds_alternative<logcat::LoadProgress>(i_event) ||
         std::holds_alternative<logcat::PanelProgress>(i_event);
}

// Whether i_newer is the same progress as i_older, but later: the load's, or
// that of the same panel. As EventOutbox merges them.
bool replaces(const logcat::Event& i_newer, const logcat::Event& i_older) {
  if (const auto* const newer = std::get_if<logcat::PanelProgress>(&i_newer)) {
    const auto* const older = std::get_if<logcat::PanelProgress>(&i_older);
    return older != nullptr && older->panel == newer->panel;
  }
  return std::holds_alternative<logcat::LoadProgress>(i_newer) &&
         std::holds_alternative<logcat::LoadProgress>(i_older);
}

}  // namespace

ProgressPacer::ProgressPacer(const std::chrono::milliseconds i_interval)
    : m_interval(i_interval) {}

std::vector<logcat::Event> ProgressPacer::take(
    std::vector<logcat::Event> i_events, const Clock::time_point i_now) {
  bool urgent = false;
  for (logcat::Event& event : i_events) {
    urgent = urgent || !isProgress(event);
    hold(std::move(event));
  }
  const bool rested = !m_lastSent || i_now - *m_lastSent >= m_interval;
  if (m_waiting.empty() || !(urgent || rested)) {
    return {};
  }
  m_lastSent = i_now;
  return std::exchange(m_waiting, {});
}

std::optional<ProgressPacer::Clock::time_point> ProgressPacer::due() const {
  if (m_waiting.empty()) {
    return std::nullopt;
  }
  // Something waits only after a send: take sends at once otherwise.
  return m_lastSent.value_or(Clock::time_point{}) + m_interval;
}

void ProgressPacer::hold(logcat::Event i_event) {
  if (isProgress(i_event)) {
    std::erase_if(m_waiting, [&i_event](const logcat::Event& i_waiting) {
      return replaces(i_event, i_waiting);
    });
  }
  m_waiting.push_back(std::move(i_event));
}

}  // namespace iv::host
