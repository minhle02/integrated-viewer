#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "Looper.h"
#include "cache/Journal.h"
#include "iv/ports/CacheStore.h"

namespace iv::logcat {

// A thread that follows the caches another engine writes, for one run. Every
// period it reads what was added to their journals, and posts JournalGrew. If
// a journal has nothing new and its writer's lock is free, the writer is gone:
// it takes the lock and posts WriterGone, unless the journal was sealed after
// all. A cache stops being watched once it is sealed or taken over.
class JournalWatcher {
 public:
  JournalWatcher(std::shared_ptr<Looper> i_looper, const uint64_t i_run,
                 const std::chrono::milliseconds i_period);
  JournalWatcher(const JournalWatcher&) = delete;
  JournalWatcher& operator=(const JournalWatcher&) = delete;
  // Stops the thread and waits for it.
  ~JournalWatcher();

  // Watches a file's cache from what has been read of its journal.
  void watch(const uint32_t i_file,
             std::shared_ptr<ports::CacheFolder> i_folder, JournalRead i_read);

 private:
  struct Watched {
    uint32_t file = 0U;
    std::shared_ptr<ports::CacheFolder> folder;
    JournalRead read;
  };

  void loop(const std::stop_token& i_stop);

  // Looks at one cache, and says whether to go on watching it.
  bool look(Watched& io_watched);

  std::shared_ptr<Looper> m_looper;
  uint64_t m_run;
  std::chrono::milliseconds m_period;
  std::mutex m_mutex;
  std::condition_variable_any m_wake;
  std::vector<Watched> m_watched;  // guarded by m_mutex
  std::jthread m_thread;           // last, so that it stops first
};

}  // namespace iv::logcat
