#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

#include "Looper.h"
#include "cache/CacheCheck.h"
#include "cache/CacheFolders.h"
#include "cache/FileCache.h"
#include "cache/JournalWatcher.h"
#include "cache/PlanSource.h"
#include "iv/logcat/api/Event.h"
#include "iv/ports/CacheStore.h"
#include "iv/ports/Executor.h"
#include "iv/ports/FileSystem.h"

namespace iv::logcat {

// The caches of the files of one load: the state of each, their folders, which
// the readers share, and the watching of those that other engines write. It is
// used on the session thread.
//
// With a store, the files of a list are to be checked, one after another.
// Without one, every file is text. The one file of a capture is not checked:
// its cache is made at once, to be written as the capture arrives, if it can
// be.
class FileCaches {
 public:
  // i_files, i_store, i_refs and i_followers must outlive this object.
  // i_store may be null. The tasks that follow caches go to i_followers.
  // With i_capture, i_refs is the one file of a capture. i_run is the number
  // of the load, which what is watched is reported with.
  FileCaches(ports::FileSystem& i_files, ports::CacheStore* const i_store,
             const std::vector<ports::FileRef>& i_refs, const bool i_capture,
             std::shared_ptr<Looper> i_looper, ports::Executor& i_followers,
             const uint64_t i_run,
             const std::chrono::milliseconds i_followPeriod);
  FileCaches(const FileCaches&) = delete;
  FileCaches& operator=(const FileCaches&) = delete;

  // The file whose check comes next, if one is still to be checked.
  std::optional<uint32_t> nextUnchecked() const;

  // Takes what the check of that file found, and gives how the file is read.
  FilePlan checked(const uint32_t i_file, FileCheck i_check);

  // The writer of a followed cache is gone: goes on writing it, if it can.
  void writerGone(const uint32_t i_file,
                  std::shared_ptr<ports::WriterLock> i_lock);

  // The timer of the watcher fired.
  void journalPeriod();

  // The watcher's task is done: gives what it found.
  std::vector<JournalNews> journalLooked(JournalLooked i_looked);

  // Seals the cache of a file, if it is written here, as covering i_size bytes.
  void seal(const uint32_t i_file, const uint64_t i_size);

  FileCache& at(const uint32_t i_file) { return m_files.at(i_file); }

  // What the check found of each file, or text for one not checked.
  const std::vector<CacheState>& found() const { return m_found; }

  std::shared_ptr<const CacheFolders> folders() const { return m_folders; }

 private:
  // Makes the cache of a capture, unless it cannot be kept or another writes
  // it.
  void startCapture(ports::FileSystem& i_files, ports::CacheStore& i_store);

  const std::vector<ports::FileRef>& m_refs;
  std::shared_ptr<Looper> m_looper;
  ports::Executor& m_followers;
  uint64_t m_run;
  std::chrono::milliseconds m_followPeriod;
  std::shared_ptr<CacheFolders> m_folders;  // shared with the readers
  std::vector<FileCache> m_files;           // one per path
  std::vector<CacheState> m_found;          // one per path
  uint32_t m_checked = 0U;                  // files checked
  uint32_t m_checkCount = 0U;               // files to check
  // While caches are followed.
  std::unique_ptr<JournalWatcher> m_watcher;
};

}  // namespace iv::logcat
