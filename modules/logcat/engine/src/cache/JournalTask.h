#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "LiveInput.h"
#include "Looper.h"
#include "cache/WatchedCache.h"
#include "iv/ports/Executor.h"

namespace iv::logcat {

// Looks once at the caches that a run follows, which it has on lease. For
// each, it reads what was added to the journal. If a journal has nothing new
// and its writer's lock is free, the writer is gone: it takes the lock, unless
// the journal was sealed after all. It posts one JournalLooked: the caches to
// go on watching, and what it found.
class JournalTask final : public ports::Task {
 public:
  JournalTask(std::shared_ptr<Looper> i_looper, const uint64_t i_run,
              std::vector<WatchedCache> i_watched);

  ports::TaskPriority priority() const override;
  void run() noexcept override;

  // Looks at one cache of run i_run, and adds what it found to o_news. Says
  // whether to go on watching it: not once it is sealed or taken over.
  static bool look(const uint64_t i_run, WatchedCache& io_watched,
                   std::vector<JournalNews>& o_news);

 private:
  std::shared_ptr<Looper> m_looper;
  uint64_t m_run;
  std::vector<WatchedCache> m_watched;  // on lease
};

}  // namespace iv::logcat
