#include "iv/scrcpy/app/MirrorEffects.h"

#include <variant>

#include "iv/mvu/Overloaded.h"

namespace iv::scrcpy {

MirrorEffects::MirrorEffects(Mirror& o_mirror, ports::DeviceService& o_devices)
    : m_mirror(o_mirror), m_devices(o_devices) {}

void MirrorEffects::run(const MirrorCmd& i_cmd,
                        const mvu::Dispatch<MirrorMsg>& /*i_dispatch*/) {
  std::visit(
      mvu::Overloaded{
          [this](const StartMirror& i_start) {
            m_mirror.start(i_start.request);
          },
          [this](const StopMirror&) { m_mirror.stop(); },
          [this](const SendControl& i_send) { m_mirror.send(i_send.message); },
          [this](const ListDisplays& i_list) {
            m_mirror.listDisplays(i_list.serial, i_list.ticket);
          },
          [this](const RunShell& i_shell) {
            m_mirror.shell(i_shell.serial, i_shell.command);
          },
          [this](const RetryDevices&) { m_devices.retry(); },
      },
      i_cmd);
}

}  // namespace iv::scrcpy
