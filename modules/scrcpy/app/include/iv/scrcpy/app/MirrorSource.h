#pragma once

#include <functional>
#include <mutex>
#include <optional>

#include "iv/mvu/Dispatch.h"
#include "iv/mvu/Source.h"
#include "iv/ports/DeviceService.h"
#include "iv/scrcpy/api/Mirror.h"
#include "iv/scrcpy/app/MirrorMsg.h"

namespace iv::scrcpy {

// Brings the devices, and the news of the mirror, to the app. It watches the
// devices from its creation to its end.
class MirrorSource final : public mvu::Source<MirrorMsg>,
                           private ports::DeviceListener {
 public:
  // Both must outlive this object. i_wake is called when there is news, on any
  // thread: it makes the app poll. It must not throw.
  MirrorSource(Mirror& o_mirror, ports::DeviceService& o_devices,
               std::function<void()> i_wake);
  MirrorSource(const MirrorSource&) = delete;
  MirrorSource& operator=(const MirrorSource&) = delete;
  ~MirrorSource() override;

  void poll(const mvu::Dispatch<MirrorMsg>& i_dispatch) override;

 private:
  void devicesChanged(const ports::DeviceSnapshot& i_snapshot) override;

  Mirror& m_mirror;
  ports::DeviceService& m_devices;
  std::function<void()> m_wake;

  std::mutex m_mutex;
  std::optional<ports::DeviceSnapshot> m_snapshot;  // the newest, not yet sent
};

}  // namespace iv::scrcpy
