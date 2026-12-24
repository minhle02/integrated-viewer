#include "AutoStart.h"

#include <cstddef>

namespace iv::apps {

AutoStart::AutoStart(const devicebar::LinkSet i_widgets, const bool i_atStart,
                     const Clock::time_point i_now,
                     const Clock::duration i_patience)
    : m_widgets(i_widgets), m_patience(i_patience) {
  for (size_t index = 0U; index < m_waits.size(); ++index) {
    if (i_atStart && m_widgets.test(index)) {
      m_waits[index].waiting = true;
      m_waits[index].deadline = i_now + i_patience;
    }
  }
}

void AutoStart::run(const devicebar::DeviceBarState& i_state,
                    const std::span<FeatureLink* const> i_links,
                    const mvu::Dispatch<devicebar::DeviceBarMsg>& i_bar,
                    const Clock::time_point i_now) {
  for (size_t index = 0U; index < i_links.size() && index < m_waits.size();
       ++index) {
    if (m_widgets.test(index)) {
      runOne(m_waits[index], *i_links[index], i_state, i_bar, i_now);
    }
  }
}

void AutoStart::runOne(Wait& o_wait, FeatureLink& o_link,
                       const devicebar::DeviceBarState& i_state,
                       const mvu::Dispatch<devicebar::DeviceBarMsg>& i_bar,
                       const Clock::time_point i_now) const {
  if (o_link.active()) {
    // Started, by this or by the user: the wait is over, and the widget is the
    // user's now. A stop by the user is then not a loss.
    o_wait.waiting = false;
    o_wait.wasActive = true;
    o_wait.serial = o_link.chosen();
    return;
  }
  if (o_wait.wasActive) {
    o_wait.wasActive = false;
    if (o_link.lost() && o_wait.serial) {
      o_wait = {.waiting = true,
                .afterLoss = true,
                .serial = o_wait.serial,
                .deadline = i_now + m_patience};
    }
  }
  if (!o_wait.waiting) {
    return;
  }
  if (i_now >= o_wait.deadline) {
    o_wait.waiting = false;
    return;
  }

  // The device to wait for.
  std::optional<std::string> serial = i_state.chosen;
  if (o_wait.afterLoss) {
    serial = o_wait.serial;
    if (!o_link.hasReady(*serial)) {
      o_wait.deviceGone = true;
      return;
    }
    if (!o_wait.deviceGone) {
      return;  // the device never went: the end was not a disconnect
    }
    if (i_state.chosen && i_state.chosen != serial) {
      o_wait.waiting = false;  // the user chose another device meanwhile
      return;
    }
    if (!i_state.chosen) {
      // The device bar let go of the device when it went. It has it again, as
      // it would for a click on it. With a widget active it would ask first.
      if (i_state.active.none()) {
        i_bar.send(devicebar::DevicePicked{*serial});
      }
      return;
    }
  }
  if (!serial || o_link.chosen() != serial || !o_link.hasReady(*serial)) {
    return;  // the hand-over gives it first
  }
  o_wait.waiting = false;
  o_link.start();
}

}  // namespace iv::apps
