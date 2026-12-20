#pragma once

#include "iv/mvu/Dispatch.h"
#include "iv/mvu/EffectRunner.h"
#include "iv/ports/DeviceService.h"
#include "iv/scrcpy/api/Mirror.h"
#include "iv/scrcpy/app/MirrorCmd.h"
#include "iv/scrcpy/app/MirrorMsg.h"

namespace iv::scrcpy {

// Carries out the app's commands: those about a mirror go to the mirror, and
// the retry to the devices.
class MirrorEffects final : public mvu::EffectRunner<MirrorCmd, MirrorMsg> {
 public:
  // Both must outlive this object.
  MirrorEffects(Mirror& o_mirror, ports::DeviceService& o_devices);

  void run(const MirrorCmd& i_cmd,
           const mvu::Dispatch<MirrorMsg>& i_dispatch) override;

 private:
  Mirror& m_mirror;
  ports::DeviceService& m_devices;
};

}  // namespace iv::scrcpy
