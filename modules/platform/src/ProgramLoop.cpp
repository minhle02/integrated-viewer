#include "iv/platform/ProgramLoop.h"

namespace iv::platform {

ProgramLoop::ProgramLoop() : m_worker(1U) {}

ProgramLoop::~ProgramLoop() { shutdown(); }

ProgramLoop::Running ProgramLoop::start() {
  m_loop->start();
  return Running(*this);
}

void ProgramLoop::shutdown() {
  m_loop->shutdown();
  if (m_cpu) {
    m_cpu->shutdown();
  }
  m_worker.shutdown();
}

}  // namespace iv::platform
