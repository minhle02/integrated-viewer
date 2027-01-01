#pragma once

#include <cstdint>
#include <functional>

#include "iv/logcat/api/Engine.h"
#include "iv/logcat/api/Streamer.h"
#include "iv/logcat/app/AppMsg.h"
#include "iv/logcat/app/Cmd.h"
#include "iv/logcat/app/FileDialogs.h"
#include "iv/logcat/app/Host.h"
#include "iv/logcat/app/volumes/Volumes.h"
#include "iv/mvu/Dispatch.h"
#include "iv/mvu/EffectRunner.h"

namespace iv::kvstorage {
class Store;
}  // namespace iv::kvstorage

namespace iv::logcat {

// Carries out the app's commands: requests go to the engine, those about a
// stream to the streamer, those about a file or a folder to its volume, those
// about a setting to the store, the rest to the host.
class LogcatEffects final : public mvu::EffectRunner<Cmd, AppMsg> {
 public:
  // All must outlive this object. i_dialogs is null on a system that has none,
  // and i_streamer where there are no devices. i_store is null where nothing
  // keeps settings: the commands about them are then dropped.
  LogcatEffects(Engine& i_engine, Host& i_host, const Volumes& i_volumes,
                FileDialogs* const i_dialogs = nullptr,
                Streamer* const i_streamer = nullptr,
                kvstorage::Store* const i_store = nullptr);

  // Has the source with this number, of its SourceOpened, save its log. What it
  // sends as it goes comes later, never within the call.
  using SourceSaver = std::function<void(uint64_t)>;
  // Without one, the save of a source fails.
  void setSourceSaver(SourceSaver i_saver);

  void run(const Cmd& i_cmd, const mvu::Dispatch<AppMsg>& i_dispatch) override;

 private:
  // Keeps a setting, if there is a store. A setting that the store refuses is
  // logged.
  void put(const PutSetting& i_put);
  void putVersion(const PutVersion& i_put);

  Engine& m_engine;
  Host& m_host;
  const Volumes& m_volumes;
  FileDialogs* m_dialogs;
  Streamer* m_streamer;
  kvstorage::Store* m_store;
  SourceSaver m_sourceSaver;
};

}  // namespace iv::logcat
