#pragma once

#include <functional>
#include <mutex>
#include <optional>

#include "iv/menubar/app/MenuBarMsg.h"
#include "iv/mvu/Dispatch.h"
#include "iv/mvu/Source.h"
#include "iv/ports/DeviceService.h"

namespace iv::menubar {

// Brings the devices to the menu bar. It watches them from its creation to
// its end, beside the sources of the features, which watch them too.
class MenuBarSource final : public mvu::Source<MenuBarMsg>,
                            private ports::DeviceListener {
 public:
  // i_devices must outlive this object. i_wake is called when there is news, on
  // any thread: it makes the app poll. It must not throw.
  MenuBarSource(ports::DeviceService& o_devices, std::function<void()> i_wake);
  MenuBarSource(const MenuBarSource&) = delete;
  MenuBarSource& operator=(const MenuBarSource&) = delete;
  ~MenuBarSource() override;

  void poll(const mvu::Dispatch<MenuBarMsg>& i_dispatch) override;

 private:
  void devicesChanged(const ports::DeviceSnapshot& i_snapshot) override;

  ports::DeviceService& m_devices;
  std::function<void()> m_wake;
  std::mutex m_mutex;
  std::optional<ports::DeviceSnapshot> m_snapshot;  // the newest, not yet sent
};

}  // namespace iv::menubar
