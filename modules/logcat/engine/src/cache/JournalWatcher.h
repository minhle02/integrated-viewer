#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <vector>

#include "LiveInput.h"
#include "Looper.h"
#include "cache/Journal.h"
#include "cache/WatchedCache.h"
#include "iv/base/TimerKey.h"
#include "iv/ports/CacheStore.h"
#include "iv/ports/Executor.h"

namespace iv::logcat {

// Follows the caches another engine writes, for one run, on the session
// thread. Every period, a timer of the looper fires, and the watcher gives
// its caches on lease to a JournalTask. When the task's result comes, the
// caches that are still followed come back, and the next period starts. A
// cache stops being followed once it is sealed or taken over.
class JournalWatcher {
 public:
  // i_executor must outlive this object, or stop first.
  JournalWatcher(std::shared_ptr<Looper> i_looper, ports::Executor& i_executor,
                 const uint64_t i_run,
                 const std::chrono::milliseconds i_period);
  JournalWatcher(const JournalWatcher&) = delete;
  JournalWatcher& operator=(const JournalWatcher&) = delete;
  // Cancels its timer. A task that is out keeps the caches, and its result is
  // dropped by the session.
  ~JournalWatcher();

  // Follows a file's cache from what has been read of its journal.
  void watch(const uint32_t i_file,
             std::shared_ptr<ports::CacheFolder> i_folder, JournalRead i_read);

  // The timer fired: gives the caches to a task.
  void period();

  // The task is done: takes back the caches it still follows, and gives what
  // it found.
  std::vector<JournalNews> looked(JournalLooked i_looked);

 private:
  // Starts the timer, if a cache is followed and none is on lease.
  void arm();

  base::TimerKey key() const;

  std::shared_ptr<Looper> m_looper;
  ports::Executor& m_executor;
  uint64_t m_run;
  std::chrono::milliseconds m_period;
  std::vector<WatchedCache> m_watched;  // not on lease
  bool m_armed = false;                 // the timer runs
  bool m_leased = false;                // a task has caches
};

}  // namespace iv::logcat
