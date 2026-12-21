#include "TerminalLink.h"

#include <algorithm>

namespace iv::apps {

// A restart of the daemon is busy too: the terminal takes no device then.
bool TerminalLink::active() const {
  const terminal::TerminalState& state = m_runtime.state();
  return terminal::TerminalUpdate::isActive(state) ||
         state.restarting.has_value();
}

std::optional<std::string> TerminalLink::chosen() const {
  return m_runtime.state().chosen;
}

bool TerminalLink::hasReady(const std::string& i_serial) const {
  return std::ranges::any_of(
      m_runtime.state().devices, [&](const ports::Device& i_device) {
        return i_device.serial == i_serial &&
               i_device.status == ports::DEVICE_STATUS_READY;
      });
}

void TerminalLink::choose(const std::string& i_serial) {
  m_runtime.dispatch(terminal::DeviceChosen{i_serial});
}

void TerminalLink::stop() { m_runtime.dispatch(terminal::StopPressed{}); }

}  // namespace iv::apps
