#include "cache/JournalTask.h"

#include <exception>
#include <utility>

#include "iv/base/Log.h"

namespace iv::logcat {

JournalTask::JournalTask(std::shared_ptr<Looper> i_looper, const uint64_t i_run,
                         std::vector<WatchedCache> i_watched)
    : m_looper(std::move(i_looper)),
      m_run(i_run),
      m_watched(std::move(i_watched)) {}

ports::TaskPriority JournalTask::priority() const {
  return ports::TASK_PRIORITY_LOW;
}

void JournalTask::run() noexcept {
  try {
    JournalLooked looked{m_run, {}, {}};
    for (WatchedCache& one : m_watched) {
      try {
        if (look(m_run, one, looked.news)) {
          looked.watched.push_back(std::move(one));
        }
      } catch (const std::exception& error) {
        IV_LOG_ERROR("cannot follow a cache: {}", error.what());
        looked.watched.push_back(std::move(one));
      }
    }
    m_looper->post(LiveInput(std::move(looked)));
  } catch (...) {
    std::terminate();
  }
}

bool JournalTask::look(const uint64_t i_run, WatchedCache& o_watched,
                       std::vector<JournalNews>& o_news) {
  const auto readMore = [&o_watched]() -> std::vector<BlockRecord> {
    const size_t before = o_watched.read.records.size();
    auto source = o_watched.folder->read(ports::CACHE_FILE_JOURNAL);
    if (!source || !Journal::read(**source, o_watched.read)) {
      return {};
    }
    return {
        o_watched.read.records.begin() + static_cast<std::ptrdiff_t>(before),
        o_watched.read.records.end()};
  };
  std::vector<BlockRecord> added = readMore();
  std::unique_ptr<ports::WriterLock> taken;
  if (added.empty() && !o_watched.read.sealed) {
    taken = o_watched.folder->tryLock();
    if (taken) {
      // It may have sealed it just before it let go.
      added = readMore();
    }
  }
  if (!added.empty() || o_watched.read.sealed) {
    o_news.emplace_back(JournalGrew{i_run, o_watched.file, std::move(added),
                                    o_watched.read.sealed});
  }
  if (o_watched.read.sealed) {
    return false;
  }
  if (taken) {
    o_news.emplace_back(
        WriterGone{i_run, o_watched.file,
                   std::shared_ptr<ports::WriterLock>(std::move(taken))});
    return false;
  }
  return true;
}

}  // namespace iv::logcat
