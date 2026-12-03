#include "iv/logcat/app/EngineSource.h"

#include <utility>

namespace iv::logcat {

EngineSource::EngineSource(Session& i_session) : m_session(i_session) {}

void EngineSource::poll(const mvu::Dispatch<AppMsg>& i_dispatch) {
  for (Event& event : m_session.drain()) {
    i_dispatch.send(EngineEvent{std::move(event)});
  }
}

}  // namespace iv::logcat
