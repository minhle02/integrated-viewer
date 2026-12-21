#pragma once

#include <array>
#include <chrono>
#include <optional>
#include <span>
#include <string>

#include "WidgetLink.h"
#include "iv/integrated/app/IntegratedMsg.h"
#include "iv/integrated/app/IntegratedState.h"
#include "iv/mvu/Dispatch.h"

namespace iv::apps {

// Starts widgets by itself: at the start of the app, and after a device that
// went away. A widget that the user stopped is not started again.
class AutoStart {
 public:
  using Clock = std::chrono::steady_clock;

  // i_widgets are the widgets that this watches. If i_atStart, each of them
  // starts as soon as the chosen device is ready, for up to i_patience from
  // i_now.
  AutoStart(integrated::WidgetSet i_widgets, bool i_atStart,
            Clock::time_point i_now, Clock::duration i_patience);

  // Called after the hand-over, before the view draws, in each frame. i_links
  // are in the order of integrated::Widget.
  //
  // A widget waits in two cases: from the start of the app, and after it ended
  // by itself with an error (WidgetLink::lost). A wait ends when the widget
  // starts, when the user starts it, or when i_patience is over.
  //
  // After a loss the wait is for the device that the widget had. It starts
  // when that device is ready again after it was not. A device that stays
  // ready means the end was not a disconnect, so nothing starts: it would end
  // again at once.
  void run(const integrated::IntegratedState& i_state,
           std::span<WidgetLink* const> i_links,
           const mvu::Dispatch<integrated::IntegratedMsg>& i_integrated,
           Clock::time_point i_now);

 private:
  struct Wait {
    bool waiting = false;
    bool afterLoss =
        false;  // else the chosen device of the bar, from the start
    bool wasActive = false;  // in the last frame
    bool deviceGone = false;
    std::optional<std::string> serial;  // the device that the widget last had
    Clock::time_point deadline;
  };

  void runOne(Wait& o_wait, WidgetLink& o_link,
              const integrated::IntegratedState& i_state,
              const mvu::Dispatch<integrated::IntegratedMsg>& i_integrated,
              Clock::time_point i_now) const;

  integrated::WidgetSet m_widgets;
  Clock::duration m_patience;
  std::array<Wait, integrated::WIDGET_MAX> m_waits;
};

}  // namespace iv::apps
