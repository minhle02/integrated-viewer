#pragma once

#include "iv/mvu/Dispatch.h"
#include "iv/mvu/EffectRunner.h"
#include "iv/ports/DeviceService.h"
#include "iv/scrcpy/api/Mirror.h"
#include "iv/scrcpy/app/ExecInbox.h"
#include "iv/scrcpy/app/MirrorCmd.h"
#include "iv/scrcpy/app/MirrorMsg.h"

namespace iv::scrcpy {

// Carries out the app's commands: those about a mirror go to the mirror, the
// retry to the devices, and the answers of commands to the inbox.
class MirrorEffects final : public mvu::EffectRunner<MirrorCmd, MirrorMsg> {
 public:
  // All three must outlive this object.
  MirrorEffects(Mirror& o_mirror, ports::DeviceService& o_devices,
                ExecInbox& o_inbox);

  void run(const MirrorCmd& i_cmd,
           const mvu::Dispatch<MirrorMsg>& i_dispatch) override;

 private:
  Mirror& m_mirror;
  ports::DeviceService& m_devices;
  ExecInbox& m_inbox;
};

}  // namespace iv::scrcpy
