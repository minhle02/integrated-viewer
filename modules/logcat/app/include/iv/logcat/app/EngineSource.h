#pragma once

#include "iv/logcat/app/AppMsg.h"
#include "iv/logcat/engine/Session.h"
#include "iv/mvu/Dispatch.h"
#include "iv/mvu/Source.h"

namespace iv::logcat {

// Brings the engine's events to the app.
class EngineSource final : public mvu::Source<AppMsg> {
 public:
  // i_session must outlive this object.
  explicit EngineSource(Session& i_session);

  void poll(const mvu::Dispatch<AppMsg>& i_dispatch) override;

 private:
  Session& m_session;
};

}  // namespace iv::logcat
