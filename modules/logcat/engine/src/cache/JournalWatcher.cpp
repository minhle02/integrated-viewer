#include "cache/JournalWatcher.h"

#include <iterator>
#include <utility>

#include "iv/base/Log.h"

namespace iv::logcat {

JournalWatcher::JournalWatcher(std::shared_ptr<Looper> i_looper,
                               const uint64_t i_run,
                               const std::chrono::milliseconds i_period)
    : m_looper(std::move(i_looper)),
      m_run(i_run),
      m_period(i_period),
      m_thread([this](const std::stop_token& i_stop) { loop(i_stop); }) {}

JournalWatcher::~JournalWatcher() {
  m_thread.request_stop();
  m_wake.notify_all();
}

void JournalWatcher::watch(const uint32_t i_file,
                           std::shared_ptr<ports::CacheFolder> i_folder,
                           JournalRead i_read) {
  const std::lock_guard lock(m_mutex);
  m_watched.push_back({i_file, std::move(i_folder), std::move(i_read)});
}

void JournalWatcher::loop(const std::stop_token& i_stop) {
  std::unique_lock lock(m_mutex);
  while (!i_stop.stop_requested()) {
    m_wake.wait_for(lock, i_stop, m_period, [] { return false; });
    if (i_stop.stop_requested()) {
      return;
    }
    // The files are looked at without the lock, which watch() may want.
    std::vector<Watched> watched = std::move(m_watched);
    m_watched.clear();
    lock.unlock();
    std::vector<Watched> kept;
    for (Watched& one : watched) {
      try {
        if (look(one)) {
          kept.push_back(std::move(one));
        }
      } catch (const std::exception& error) {
        IV_LOG_ERROR("cannot follow a cache: {}", error.what());
        kept.push_back(std::move(one));
      }
    }
    lock.lock();
    std::move(kept.begin(), kept.end(), std::back_inserter(m_watched));
  }
}

bool JournalWatcher::look(Watched& io_watched) {
  const auto readMore = [&io_watched]() -> std::vector<BlockRecord> {
    const size_t before = io_watched.read.records.size();
    auto source = io_watched.folder->read(ports::CACHE_FILE_JOURNAL);
    if (!source || !Journal::read(**source, io_watched.read)) {
      return {};
    }
    return {
        io_watched.read.records.begin() + static_cast<std::ptrdiff_t>(before),
        io_watched.read.records.end()};
  };
  std::vector<BlockRecord> added = readMore();
  std::unique_ptr<ports::WriterLock> taken;
  if (added.empty() && !io_watched.read.sealed) {
    taken = io_watched.folder->tryLock();
    if (taken) {
      // It may have sealed it just before it let go.
      added = readMore();
    }
  }
  if (!added.empty() || io_watched.read.sealed) {
    m_looper->post(LiveInput(JournalGrew{
        m_run, io_watched.file, std::move(added), io_watched.read.sealed}));
  }
  if (io_watched.read.sealed) {
    return false;
  }
  if (taken) {
    m_looper->post(LiveInput(
        WriterGone{m_run, io_watched.file,
                   std::shared_ptr<ports::WriterLock>(std::move(taken))}));
    return false;
  }
  return true;
}

}  // namespace iv::logcat
