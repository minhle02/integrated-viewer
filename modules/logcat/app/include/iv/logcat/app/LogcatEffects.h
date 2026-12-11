#pragma once

#include "iv/logcat/api/Engine.h"
#include "iv/logcat/api/Streamer.h"
#include "iv/logcat/app/AppMsg.h"
#include "iv/logcat/app/Cmd.h"
#include "iv/logcat/app/FileDialogs.h"
#include "iv/logcat/app/Host.h"
#include "iv/logcat/app/volumes/Volumes.h"
#include "iv/mvu/Dispatch.h"
#include "iv/mvu/EffectRunner.h"

namespace iv::logcat {

// Carries out the app's commands: requests go to the engine, those about a
// stream to the streamer, those about a file or a folder to its volume, the
// rest to the host.
class LogcatEffects final : public mvu::EffectRunner<Cmd, AppMsg> {
 public:
  // All must outlive this object. i_dialogs is null on a system that has none,
  // and i_streamer where there are no devices.
  LogcatEffects(Engine& i_engine, Host& i_host, const Volumes& i_volumes,
                FileDialogs* const i_dialogs = nullptr,
                Streamer* const i_streamer = nullptr);

  void run(const Cmd& i_cmd, const mvu::Dispatch<AppMsg>& i_dispatch) override;

 private:
  Engine& m_engine;
  Host& m_host;
  const Volumes& m_volumes;
  FileDialogs* m_dialogs;
  Streamer* m_streamer;
};

}  // namespace iv::logcat
