#include "LogcatLink.h"

#include <algorithm>

#include "iv/logcat/app/stream/StreamUpdate.h"

namespace iv::apps {

bool LogcatLink::active() const {
  return logcat::StreamUpdate::isActive(m_runtime.state().stream);
}

std::optional<std::string> LogcatLink::chosen() const {
  return m_runtime.state().stream.chosen;
}

bool LogcatLink::hasReady(const std::string& i_serial) const {
  return std::ranges::any_of(
      m_runtime.state().stream.devices, [&](const ports::Device& i_device) {
        return i_device.serial == i_serial &&
               i_device.status == ports::DEVICE_STATUS_READY;
      });
}

void LogcatLink::choose(const std::string& i_serial) {
  m_runtime.dispatch(logcat::ToStream{logcat::DeviceChosen{i_serial}});
}

void LogcatLink::stop() {
  m_runtime.dispatch(logcat::ToStream{logcat::StreamStopPressed{}});
}

// The log does not start by itself.
bool LogcatLink::lost() const { return false; }

void LogcatLink::start() {
  m_runtime.dispatch(logcat::ToStream{logcat::StreamStartPressed{}});
}

}  // namespace iv::apps
