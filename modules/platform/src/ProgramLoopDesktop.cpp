#include <utility>

#include "iv/io/ThreadLoop.h"
#include "iv/platform/AdbLocator.h"
#include "iv/platform/PollReactor.h"
#include "iv/platform/ProgramLoop.h"
#include "iv/platform/TunnelReactor.h"

namespace iv::platform {

std::expected<std::unique_ptr<ProgramLoop>, base::Error> ProgramLoop::make() {
  auto reactor = PollReactor::make(AdbLocator::serverPort());
  if (!reactor) {
    return std::unexpected(std::move(reactor.error()));
  }
  std::unique_ptr<ProgramLoop> loop(new ProgramLoop());
  loop->m_cpu = std::make_unique<ThreadPool>(CPU_THREADS);
  loop->m_loop = std::make_unique<io::ThreadLoop>(
      std::make_unique<TunnelReactor>(std::move(*reactor)),
      io::Executors{*loop->m_cpu, loop->m_worker});
  return loop;
}

}  // namespace iv::platform
