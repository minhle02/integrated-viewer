#include "iv/platform/BrowserLoop.h"
#include "iv/platform/ProgramLoop.h"

namespace iv::platform {

std::expected<std::unique_ptr<ProgramLoop>, base::Error> ProgramLoop::make() {
  std::unique_ptr<ProgramLoop> loop(new ProgramLoop());
  loop->m_loop = std::make_unique<BrowserLoop>(
      io::Executors{loop->m_worker, loop->m_worker});
  return loop;
}

}  // namespace iv::platform
