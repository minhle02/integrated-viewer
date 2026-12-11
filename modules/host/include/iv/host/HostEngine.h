#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <stop_token>
#include <vector>

#include "iv/host/VirtualFileSystem.h"
#include "iv/logcat/api/Engine.h"
#include "iv/logcat/engine/EngineSettings.h"
#include "iv/platform/ThreadPool.h"
#include "iv/ports/CacheStore.h"
#include "iv/ports/FileSystem.h"

namespace iv::host {

// An engine for one viewer at the other end of a connection, behind the bytes
// of the wire: requests in, events out. It has threads of its own, and never
// touches the connection. Any thread may call it.
class HostEngine {
 public:
  // i_files, and i_caches if there is one, must outlive this object. Without
  // caches every file is read as text. i_wake is called on an engine thread
  // when events are waiting, to drain them. It must not throw.
  HostEngine(VirtualFileSystem& i_files, ports::CacheStore* i_caches,
             const logcat::EngineSettings& i_settings, uint32_t i_threadCount,
             std::function<void()> i_wake);
  HostEngine(const HostEngine&) = delete;
  HostEngine& operator=(const HostEngine&) = delete;

  // Stops the engine. An open that waits for a file gives up first.
  ~HostEngine();

  // Decodes a request and posts it. The bytes of a RequestError if it is
  // refused, because it is not a request or is wrong in itself, or nothing.
  std::optional<std::vector<std::byte>> post(
      std::span<const std::byte> i_bytes);

  // The bytes of an EventBatch of the waiting events, or nothing if there are
  // none.
  std::optional<std::vector<std::byte>> drain();

 private:
  // The host's files, as this engine sees them: the HOST volume, whose paths
  // are the host's names. Its waits end when the engine goes.
  class Files final : public ports::FileSystem {
   public:
    Files(VirtualFileSystem& i_files, std::stop_token i_stop);
    std::expected<std::unique_ptr<ports::ByteSource>, base::Error> open(
        const ports::FileRef& i_file) override;
    std::expected<std::string, base::Error> identity(
        const ports::FileRef& i_file) override;

   private:
    VirtualFileSystem& m_files;
    std::stop_token m_stop;
  };

  std::stop_source m_stop;
  Files m_files;
  platform::ThreadPool m_pool;
  std::unique_ptr<logcat::Engine> m_engine;
};

}  // namespace iv::host
