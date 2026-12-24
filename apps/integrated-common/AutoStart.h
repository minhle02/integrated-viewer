#pragma once

#include <array>
#include <chrono>
#include <optional>
#include <span>
#include <string>

#include "FeatureLink.h"
#include "iv/integrated/app/IntegratedState.h"
#include "iv/menubar/app/MenuBarMsg.h"
#include "iv/menubar/app/MenuBarState.h"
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
  AutoStart(menubar::LinkSet i_widgets, bool i_atStart, Clock::time_point i_now,
            Clock::duration i_patience);

  // The widgets of i_layout that start by themselves: all but the logcat
  // widget, which is for the user.
  static menubar::LinkSet widgetsOf(integrated::Layout i_layout);

  // The widgets that this watches from now on, such as after a change of the
  // layout. Each one that comes into the set waits for i_patience from i_now,
  // as at the start of the app. Each one that leaves it stops waiting.
  void watch(menubar::LinkSet i_widgets, Clock::time_point i_now);

  // Called after the hand-over, before the view draws, in each frame. i_links
  // are in the order of integrated::Widget.
  //
  // A widget waits in two cases: from the start of the app, and after it ended
  // by itself with an error (FeatureLink::lost). A wait ends when the widget
  // starts, when the user starts it, or when i_patience is over.
  //
  // After a loss the wait is for the device that the widget had. It starts
  // when that device is ready again after it was not. A device that stays
  // ready means the end was not a disconnect, so nothing starts: it would end
  // again at once.
  //
  // A widget starts only when its link is startable. Until then, its link is
  // refreshed every 2 seconds.
  void run(const menubar::MenuBarState& i_state,
           std::span<FeatureLink* const> i_links,
           const mvu::Dispatch<menubar::MenuBarMsg>& i_bar,
           Clock::time_point i_now);

 private:
  struct Wait {
    bool waiting = false;
    bool afterLoss =
        false;  // else the chosen device of the bar, from the start
    bool wasActive = false;  // in the last frame
    bool deviceGone = false;
    // The device that the widget last had.
    std::optional<std::string> serial = std::nullopt;
    Clock::time_point deadline = {};
    // While the device is ready and the widget is not startable: when it is
    // next asked again for what it needs.
    std::optional<Clock::time_point> nextRefresh = std::nullopt;
  };

  void runOne(Wait& o_wait, FeatureLink& o_link,
              const menubar::MenuBarState& i_state,
              const mvu::Dispatch<menubar::MenuBarMsg>& i_bar,
              Clock::time_point i_now) const;

  menubar::LinkSet m_widgets;
  Clock::duration m_patience;
  std::array<Wait, integrated::WIDGET_MAX> m_waits;
};

}  // namespace iv::apps
