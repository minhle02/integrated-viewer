#pragma once

#include <functional>
#include <mutex>
#include <optional>

#include "iv/mvu/Dispatch.h"
#include "iv/mvu/Source.h"
#include "iv/ports/DeviceService.h"
#include "iv/terminal/api/Shell.h"
#include "iv/terminal/app/TerminalMsg.h"

namespace iv::terminal {

// Brings the devices, and the news of the shell, to the app. It watches the
// devices from its creation to its end.
class TerminalSource final : public mvu::Source<TerminalMsg>,
                             private ports::DeviceListener {
 public:
  // Both must outlive this object. i_wake is called when there is news, on any
  // thread: it makes the app poll. It must not throw.
  TerminalSource(Shell& o_shell, ports::DeviceService& o_devices,
                 std::function<void()> i_wake);
  TerminalSource(const TerminalSource&) = delete;
  TerminalSource& operator=(const TerminalSource&) = delete;
  ~TerminalSource() override;

  void poll(const mvu::Dispatch<TerminalMsg>& i_dispatch) override;

 private:
  void devicesChanged(const ports::DeviceSnapshot& i_snapshot) override;

  Shell& m_shell;
  ports::DeviceService& m_devices;
  std::function<void()> m_wake;

  std::mutex m_mutex;
  std::optional<ports::DeviceSnapshot> m_snapshot;  // the newest, not yet sent
};

}  // namespace iv::terminal
