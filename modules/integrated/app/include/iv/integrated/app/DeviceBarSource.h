#pragma once

#include <functional>
#include <mutex>
#include <optional>

#include "iv/integrated/app/IntegratedMsg.h"
#include "iv/mvu/Dispatch.h"
#include "iv/mvu/Source.h"
#include "iv/ports/DeviceService.h"

namespace iv::integrated {

// Brings the devices to the device bar. It watches them from its creation to
// its end, beside the sources of the features, which watch them too.
class DeviceBarSource final : public mvu::Source<IntegratedMsg>,
                              private ports::DeviceListener {
 public:
  // i_devices must outlive this object. i_wake is called when there is news, on
  // any thread: it makes the app poll. It must not throw.
  DeviceBarSource(ports::DeviceService& o_devices,
                  std::function<void()> i_wake);
  DeviceBarSource(const DeviceBarSource&) = delete;
  DeviceBarSource& operator=(const DeviceBarSource&) = delete;
  ~DeviceBarSource() override;

  void poll(const mvu::Dispatch<IntegratedMsg>& i_dispatch) override;

 private:
  void devicesChanged(const ports::DeviceSnapshot& i_snapshot) override;

  ports::DeviceService& m_devices;
  std::function<void()> m_wake;
  std::mutex m_mutex;
  std::optional<ports::DeviceSnapshot> m_snapshot;  // the newest, not yet sent
};

}  // namespace iv::integrated
