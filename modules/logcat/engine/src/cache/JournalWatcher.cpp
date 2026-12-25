#include "cache/JournalWatcher.h"

#include <iterator>
#include <utility>

#include "cache/JournalTask.h"

namespace iv::logcat {

// The owner of the timers of journal watchers, in the engine's looper. A
// watcher's own number is that of its run.
constexpr uint32_t JOURNAL_TIMER_OWNER = 1U;

JournalWatcher::JournalWatcher(std::shared_ptr<Looper> i_looper,
                               ports::Executor& i_executor,
                               const uint64_t i_run,
                               const std::chrono::milliseconds i_period)
    : m_looper(std::move(i_looper)),
      m_executor(i_executor),
      m_run(i_run),
      m_period(i_period) {}

JournalWatcher::~JournalWatcher() { m_looper->cancelTimer(key()); }

void JournalWatcher::watch(const uint32_t i_file,
                           std::shared_ptr<ports::CacheFolder> i_folder,
                           JournalRead i_read) {
  m_watched.push_back({i_file, std::move(i_folder), std::move(i_read)});
  arm();
}

void JournalWatcher::period() {
  m_armed = false;
  if (m_leased || m_watched.empty()) {
    return;
  }
  m_leased = true;
  m_executor.post(std::make_unique<JournalTask>(m_looper, m_run,
                                                std::exchange(m_watched, {})));
}

std::vector<JournalNews> JournalWatcher::looked(JournalLooked i_looked) {
  m_leased = false;
  // Caches watched while the task was out come after those it gives back.
  std::move(m_watched.begin(), m_watched.end(),
            std::back_inserter(i_looked.watched));
  m_watched = std::move(i_looked.watched);
  arm();
  return std::move(i_looked.news);
}

void JournalWatcher::arm() {
  if (m_armed || m_leased || m_watched.empty()) {
    return;
  }
  m_armed = true;
  m_looper->startTimer(key(), m_period, LiveInput(JournalPeriod{m_run}));
}

base::TimerKey JournalWatcher::key() const {
  return base::TimerKey{JOURNAL_TIMER_OWNER, static_cast<uint32_t>(m_run)};
}

}  // namespace iv::logcat
