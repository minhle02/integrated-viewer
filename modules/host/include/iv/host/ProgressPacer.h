#pragma once

#include <chrono>
#include <optional>
#include <vector>

#include "iv/logcat/api/Event.h"

namespace iv::host {

// How often the engine's progress goes to the viewer. The engine says how far
// a load or a panel has got after every block, which can be thousands of
// times a second; a viewer behind a pipe, and the VSCode webview most, pays
// for each frame. So progress waits, and the newest of each kind goes.
//
// Progress is a LoadProgress, or a PanelProgress of one panel. Any other event
// goes at once, with the progress that waits before it, in order. Progress
// alone goes at once if none went for i_interval, else when it has.
//
// Not thread-safe: the caller holds a lock around it.
class ProgressPacer {
 public:
  using Clock = std::chrono::steady_clock;

  // An interval of 0 holds nothing back.
  explicit ProgressPacer(std::chrono::milliseconds i_interval);

  // Takes the events drained at i_now, and gives those to send now, in the
  // order they came. The rest wait, for due.
  std::vector<logcat::Event> take(std::vector<logcat::Event> i_events,
                                  Clock::time_point i_now);

  // When the waiting progress is to go, as take(i_now) with no events; none if
  // none waits.
  std::optional<Clock::time_point> due() const;

 private:
  // Adds an event to those that wait. Progress replaces the older of its kind.
  void hold(logcat::Event i_event);

  std::chrono::milliseconds m_interval;
  std::vector<logcat::Event> m_waiting;
  std::optional<Clock::time_point> m_lastSent;
};

}  // namespace iv::host
