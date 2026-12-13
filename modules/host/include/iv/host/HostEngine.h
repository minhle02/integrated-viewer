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
#include "iv/logcat/api/Event.h"
#include "iv/logcat/engine/EngineSettings.h"
#include "iv/platform/ThreadPool.h"
#include "iv/ports/CacheStore.h"
#include "iv/ports/FileSystem.h"
#include "iv/ports/GrowingFiles.h"

namespace iv::host {

// What a viewer may reach besides the files the host serves, each only if the
// host that makes the engine gives it. All must outlive the engine.
struct HostEngineExtras {
  // The files of this machine, as the FILES volume.
  ports::FileSystem* disk = nullptr;
  // The logs of streams, as the CAPTURES volume, and which of them are still
  // being written: the engine follows those as they grow.
  ports::FileSystem* captures = nullptr;
  ports::GrowingFiles* growing = nullptr;
};

// An engine for one viewer at the other end of a connection, behind the bytes
// of the wire: requests in, events out. It has threads of its own, and never
// touches the connection. Any thread may call it.
class HostEngine {
 public:
  // i_files, and i_caches and i_disk if there are any, must outlive this
  // object. Without caches every file is read as text. i_wake is called on an
  // engine thread when events are waiting, to drain them. It must not throw.
  //
  // A viewer may name only the files of the host. With i_extras it may also
  // name those of this machine, or the logs of streams: the one way that a
  // viewer reaches them, so a host that must not give them passes none.
  HostEngine(VirtualFileSystem& i_files, ports::CacheStore* i_caches,
             const logcat::EngineSettings& i_settings, uint32_t i_threadCount,
             std::function<void()> i_wake,
             const HostEngineExtras& i_extras = {});
  HostEngine(const HostEngine&) = delete;
  HostEngine& operator=(const HostEngine&) = delete;

  // Stops the engine. An open that waits for a file gives up first.
  ~HostEngine();

  // Decodes a request and posts it. The bytes of a RequestError if it is
  // refused, because it is not a request or is wrong in itself, or nothing.
  std::optional<std::vector<std::byte>> post(
      std::span<const std::byte> i_bytes);

  // The waiting events as batches of at most i_maxBytes each, in order, or none
  // if there are no events. A batch that is too large is split between its
  // events. An event that alone is too large is a RowsReady or a CopyReady, the
  // only ones that hold text: it goes without its rows, and an error is logged.
  std::vector<std::vector<std::byte>> drainFrames(uint32_t i_maxBytes);

  // The waiting events, oldest first: drainFrames before they are made bytes.
  std::vector<logcat::Event> drainEvents();

  // Events as drainFrames makes them into batches.
  static std::vector<std::vector<std::byte>> frames(
      std::vector<logcat::Event> i_events, uint32_t i_maxBytes);

 private:
  // The host's files, as this engine sees them: the HOST volume, whose paths
  // are the host's names. Its waits end when the engine goes.
  class Files final : public ports::FileSystem {
   public:
    Files(VirtualFileSystem& i_files, const HostEngineExtras& i_extras,
          std::stop_token i_stop);
    std::expected<std::unique_ptr<ports::ByteSource>, base::Error> open(
        const ports::FileRef& i_file) override;
    std::expected<std::string, base::Error> identity(
        const ports::FileRef& i_file) override;

   private:
    // The file system of the volume, or null if the viewer may not reach it.
    ports::FileSystem* other(const ports::FileRef& i_file) const;

    VirtualFileSystem& m_files;
    ports::FileSystem* m_disk;
    ports::FileSystem* m_captures;
    std::stop_token m_stop;
  };

  std::stop_source m_stop;
  Files m_files;
  platform::ThreadPool m_pool;
  std::unique_ptr<logcat::Engine> m_engine;
};

}  // namespace iv::host
