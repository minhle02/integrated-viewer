#pragma once

#include "iv/logcat/api/Engine.h"
#include "iv/logcat/app/AppMsg.h"
#include "iv/mvu/Dispatch.h"
#include "iv/mvu/Source.h"

namespace iv::logcat {

// Brings the engine's events to the app.
class EngineSource final : public mvu::Source<AppMsg> {
 public:
  // i_engine must outlive this object.
  explicit EngineSource(Engine& i_engine);

  void poll(const mvu::Dispatch<AppMsg>& i_dispatch) override;

 private:
  Engine& m_engine;
};

}  // namespace iv::logcat
