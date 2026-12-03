#pragma once

#include "iv/logcat/app/AppMsg.h"
#include "iv/logcat/app/Cmd.h"
#include "iv/logcat/app/Host.h"
#include "iv/logcat/engine/InputManager.h"
#include "iv/mvu/Dispatch.h"
#include "iv/mvu/EffectRunner.h"

namespace iv::logcat {

// Carries out the app's commands: requests go to the engine, the rest to the
// host.
class LogcatEffects final : public mvu::EffectRunner<Cmd, AppMsg> {
 public:
  // Both must outlive this object.
  LogcatEffects(InputManager& i_input, Host& i_host);

  void run(const Cmd& i_cmd, const mvu::Dispatch<AppMsg>& i_dispatch) override;

 private:
  InputManager& m_input;
  Host& m_host;
};

}  // namespace iv::logcat
