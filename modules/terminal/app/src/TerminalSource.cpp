#include "iv/terminal/app/TerminalSource.h"

#include <utility>

namespace iv::terminal {

TerminalSource::TerminalSource(Shell& o_shell, ports::DeviceService& o_devices,
                               std::function<void()> i_wake)
    : m_shell(o_shell), m_devices(o_devices), m_wake(std::move(i_wake)) {
  m_devices.watch(*this);
}

TerminalSource::~TerminalSource() { m_devices.unwatch(*this); }

void TerminalSource::poll(const mvu::Dispatch<TerminalMsg>& i_dispatch) {
  std::optional<ports::DeviceSnapshot> snapshot;
  {
    const std::lock_guard lock(m_mutex);
    snapshot = std::exchange(m_snapshot, std::nullopt);
  }
  if (snapshot) {
    i_dispatch.send(DevicesChanged{std::move(*snapshot)});
  }
  for (ShellEvent& event : m_shell.drain()) {
    i_dispatch.send(FromShell{std::move(event)});
  }
}

void TerminalSource::devicesChanged(const ports::DeviceSnapshot& i_snapshot) {
  {
    const std::lock_guard lock(m_mutex);
    m_snapshot = i_snapshot;
  }
  m_wake();
}

}  // namespace iv::terminal
