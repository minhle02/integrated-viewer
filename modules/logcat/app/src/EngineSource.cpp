#include "iv/logcat/app/EngineSource.h"

#include <utility>

namespace iv::logcat {

EngineSource::EngineSource(Engine& i_engine) : m_engine(i_engine) {}

void EngineSource::poll(const mvu::Dispatch<AppMsg>& i_dispatch) {
  for (Event& event : m_engine.drain()) {
    i_dispatch.send(EngineEvent{std::move(event)});
  }
}

}  // namespace iv::logcat
