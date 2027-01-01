#pragma once

#include <emscripten/proxying.h>
#include <pthread.h>

#include <chrono>
#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "iv/base/Error.h"
#include "iv/ports/TempFileStore.h"

namespace iv::platform {

// Temporary files in the origin's private file system (OPFS), each at
// <folder>/<name>, named as TempFileName says. Web only.
//
// A file is written through a handle that stays on the thread that made it, so
// one thread of this store's own does all the work, and the callers sleep until
// it is done. None of them may be the browser's main thread.
class OpfsTempFileStore final : public ports::TempFileStore {
 public:
  // i_folder is a folder at the root, made when the first file is. i_prefix is
  // part of every name. Starts the store's thread, without waiting for it.
  OpfsTempFileStore(std::string i_folder, std::string i_prefix);
  OpfsTempFileStore(const OpfsTempFileStore&) = delete;
  OpfsTempFileStore& operator=(const OpfsTempFileStore&) = delete;
  // Ends the thread and waits for it, so not on the main thread. What the store
  // gave out must be gone by then.
  ~OpfsTempFileStore() override;

  // The store's thread, where another store of OPFS may make its calls too. It
  // lives as long as this object.
  struct Worker {
    emscripten::ProxyingQueue& queue;
    pthread_t thread;
  };
  Worker worker();

  std::expected<std::unique_ptr<ports::ByteSource>, base::Error> open(
      const ports::FileRef& i_file) override;
  std::expected<std::unique_ptr<ports::TempFile>, base::Error> create()
      override;
  // A file that another tab holds open is left, and is in use. Its cache is the
  // browser's own, removed when the app next starts.
  std::expected<ports::RemoveOutcome, base::Error> remove(
      const std::filesystem::path& i_path) override;
  // Files that cannot be read for their time and size, such as one another tab
  // holds, are left out. Like all calls it waits for the browser.
  std::expected<std::vector<ports::StoredFile>, base::Error> list() override;
  // A file that another tab holds open cannot be deleted, and is left.
  // Whether a writer holds the file, in this tab or in another one of the
  // same origin.
  std::expected<bool, base::Error> isWritten(
      const ports::FileRef& i_file) override;
  std::expected<void, base::Error> removeOlderThan(
      const std::chrono::system_clock::time_point i_limit) override;

 private:
  std::string m_folder;
  std::string m_prefix;
  emscripten::ProxyingQueue m_queue;  // takes calls to the thread
  std::jthread m_thread;  // last, so that it ends before what it uses
};

}  // namespace iv::platform
