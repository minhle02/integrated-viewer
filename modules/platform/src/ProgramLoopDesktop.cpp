#include <utility>

#include "iv/io/ThreadLoop.h"
#include "iv/platform/AdbLocator.h"
#include "iv/platform/PollReactor.h"
#include "iv/platform/ProgramLoop.h"

namespace iv::platform {

std::expected<std::unique_ptr<ProgramLoop>, base::Error> ProgramLoop::make() {
  auto reactor = PollReactor::make(AdbLocator::serverPort());
  if (!reactor) {
    return std::unexpected(std::move(reactor.error()));
  }
  std::unique_ptr<ProgramLoop> loop(new ProgramLoop());
  loop->m_loop = std::make_unique<io::ThreadLoop>(
      std::move(*reactor), io::Executors{loop->m_worker, loop->m_worker});
  return loop;
}

}  // namespace iv::platform
