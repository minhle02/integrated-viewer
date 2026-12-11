#include "cache/FileCaches.h"

#include <cassert>
#include <string>
#include <utility>

#include "iv/base/Log.h"
#include "iv/base/PathText.h"

namespace iv::logcat {

FileCaches::FileCaches(ports::FileSystem& i_files,
                       ports::CacheStore* const i_store,
                       const std::vector<std::filesystem::path>& i_paths,
                       const bool i_capture, std::shared_ptr<Looper> i_looper,
                       const uint64_t i_run,
                       const std::chrono::milliseconds i_followPeriod)
    : m_paths(i_paths),
      m_looper(std::move(i_looper)),
      m_run(i_run),
      m_followPeriod(i_followPeriod),
      m_folders(std::make_shared<CacheFolders>(i_paths.size())),
      m_found(i_paths.size(), CACHE_STATE_TEXT) {
  const bool check = i_store != nullptr && !i_capture;
  m_files.reserve(i_paths.size());
  for (size_t file = 0U; file < i_paths.size(); ++file) {
    m_files.emplace_back(check ? CacheStatus{CacheUnchecked{}}
                               : CacheStatus{CacheText{}});
  }
  if (check) {
    m_checkCount = static_cast<uint32_t>(i_paths.size());
  }
  if (i_capture && i_store != nullptr) {
    startCapture(i_files, *i_store);
  }
}

std::optional<uint32_t> FileCaches::nextUnchecked() const {
  if (m_checked < m_checkCount) {
    return m_checked;
  }
  return std::nullopt;
}

FilePlan FileCaches::checked(const uint32_t i_file, FileCheck i_check) {
  assert(i_file == m_checked);
  m_found.at(i_file) = i_check.state;
  m_folders->at(i_file) = i_check.folder;

  FilePlan plan;
  plan.folder = i_check.folder;
  for (const BlockRecord& record : i_check.records) {
    plan.records.push_back(std::make_shared<const BlockRecord>(record));
  }
  if (i_check.state == CACHE_STATE_SEALED) {
    plan.textAfter = false;
  } else if (i_check.state == CACHE_STATE_FOLLOWED) {
    plan.following = true;
    plan.textAfter = false;
    if (!m_watcher) {
      m_watcher =
          std::make_unique<JournalWatcher>(m_looper, m_run, m_followPeriod);
    }
    m_watcher->watch(i_file, i_check.folder, std::move(i_check.journal));
  }
  FileCache& cache = m_files.at(i_file);
  cache.found(i_check);
  plan.splitDates = cache.isBuilding();
  ++m_checked;
  return plan;
}

void FileCaches::writerGone(const uint32_t i_file,
                            std::shared_ptr<ports::WriterLock> i_lock) {
  const std::filesystem::path& path = m_paths.at(i_file);
  IV_LOG_INFO("the writer of the cache of {} is gone: going on with it",
              base::PathText::utf8(path));
  m_files.at(i_file).takeOver(std::move(i_lock), *m_folders->at(i_file), path);
}

void FileCaches::seal(const uint32_t i_file, const uint64_t i_size) {
  m_files.at(i_file).seal(i_size, m_paths.at(i_file));
}

void FileCaches::startCapture(ports::FileSystem& i_files,
                              ports::CacheStore& i_store) {
  const std::filesystem::path& path = m_paths.front();
  const auto fileIdentity = i_files.identity(path);
  if (!fileIdentity) {
    return;
  }
  const std::string identity = CacheCheck::keyOf(*fileIdentity);
  std::shared_ptr<ports::CacheFolder> folder = i_store.open(path, identity);
  if (!folder) {
    return;
  }
  std::unique_ptr<ports::WriterLock> lock = folder->tryLock();
  if (!lock) {
    return;
  }
  auto writer = CacheWriter::create(std::move(lock), *folder, identity);
  if (!writer) {
    IV_LOG_WARNING("no cache for the capture {}: {}",
                   base::PathText::utf8(path), writer.error().message);
    return;
  }
  m_folders->front() = std::move(folder);
  m_files.front() = FileCache(CacheIdle{std::move(*writer)});
}

}  // namespace iv::logcat
