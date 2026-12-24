#include "ScrcpyLink.h"

#include <algorithm>
#include <variant>

namespace iv::apps {

bool ScrcpyLink::active() const {
  return scrcpy::MirrorUpdate::isActive(m_runtime.state());
}

std::optional<std::string> ScrcpyLink::chosen() const {
  return m_runtime.state().chosen;
}

bool ScrcpyLink::hasReady(const std::string& i_serial) const {
  return std::ranges::any_of(
      m_runtime.state().devices, [&](const ports::Device& i_device) {
        return i_device.serial == i_serial &&
               i_device.status == ports::DEVICE_STATUS_READY;
      });
}

void ScrcpyLink::choose(const std::string& i_serial) {
  m_runtime.dispatch(scrcpy::DeviceChosen{i_serial});
}

void ScrcpyLink::stop() { m_runtime.dispatch(scrcpy::StopPressed{}); }

bool ScrcpyLink::lost() const {
  const auto* const stopped =
      std::get_if<scrcpy::MirrorStopped>(&m_runtime.state().phase);
  return stopped != nullptr && stopped->error.has_value();
}

void ScrcpyLink::start() { m_runtime.dispatch(scrcpy::StartPressed{}); }

bool ScrcpyLink::startable() const {
  const scrcpy::MirrorState& state = m_runtime.state();
  return !state.displays.empty() &&
         scrcpy::MirrorUpdate::startBlock(state).empty();
}

void ScrcpyLink::refresh() { m_runtime.dispatch(scrcpy::DisplaysAsked{}); }

}  // namespace iv::apps
