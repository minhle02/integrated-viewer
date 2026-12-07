#pragma once

#include <emscripten/proxying.h>

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <thread>

#include "iv/ports/CacheStore.h"

namespace iv::platform {

// Caches in the origin's private file system (OPFS), at
// <root>/<name>/<identity>/, with the files journal, blocks.pack and
// writer.lock. The lock is a sync access handle on writer.lock, which no other
// tab can have at the same time. Web only.
//
// As with OpfsTempFileStore, one thread of the store's own does all the work,
// and the callers sleep until it is done. None of them may be the browser's
// main thread.
class OpfsCacheStore final : public ports::CacheStore {
 public:
  // Starts the store's thread, without waiting for it.
  explicit OpfsCacheStore(std::string i_root = "iv_cache");
  OpfsCacheStore(const OpfsCacheStore&) = delete;
  OpfsCacheStore& operator=(const OpfsCacheStore&) = delete;
  // Ends the thread and waits for it, so not on the main thread. What the store
  // gave out must be gone by then.
  ~OpfsCacheStore() override;

  std::unique_ptr<ports::CacheFolder> open(
      const std::filesystem::path& i_source,
      std::string_view i_identity) override;
  void removeOthers(const std::filesystem::path& i_source,
                    std::string_view i_identity) override;

  // Removes every cache whose lock is free. The browser's caches last only
  // while the app is open, so this is done when it starts.
  void removeAll();

 private:
  std::string folderOf(const std::filesystem::path& i_source) const;

  std::string m_root;
  emscripten::ProxyingQueue m_queue;  // takes calls to the thread
  std::jthread m_thread;  // last, so that it ends before what it uses
};

}  // namespace iv::platform
