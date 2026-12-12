#pragma once

#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <semaphore>
#include <span>
#include <stop_token>
#include <thread>
#include <vector>

#include "iv/bridge/RpcBridge.h"
#include "iv/host/Frame.h"
#include "iv/host/HostEngine.h"
#include "iv/host/VirtualFileSystem.h"
#include "iv/platform/StdFileSystem.h"
#include "iv/ports/ByteLink.h"

namespace iv::logcat {

// An engine reached as the web app reaches one that a host runs: an RpcBridge
// whose link hands each message straight to a HostEngine in this process, and
// a thread that drains the host's engine as it wakes, as a host does, and hands
// what it drains back. Only bytes cross between the two.
class RemoteRig final : public ports::ByteLink {
 public:
  // i_wake is the app's: events are waiting.
  explicit RemoteRig(std::function<void()> i_wake)
      : m_bridge(*this, std::move(i_wake)),
        m_host(std::make_unique<host::HostEngine>(
            m_files, nullptr, EngineSettings{}, 4U,
            [this] { m_pending.release(); })),
        m_pump([this](const std::stop_token& i_stop) { pump(i_stop); }) {}
  RemoteRig(const RemoteRig&) = delete;
  RemoteRig& operator=(const RemoteRig&) = delete;
  ~RemoteRig() override {
    m_pump.request_stop();
    m_pending.release();
    m_pump.join();
    m_host.reset();
  }

  Engine& engine() { return m_bridge; }

  // The host serves the files that are there, by their paths, whole.
  void serve(const std::vector<std::filesystem::path>& i_paths) {
    for (const std::filesystem::path& path : i_paths) {
      if (const auto identity =
              m_disk.identity({ports::VOLUME_ID_FILES, path})) {
        m_files.add(path, {path, *identity});
        m_files.complete(path);
      }
    }
  }

  void send(const std::span<const std::byte> i_message) override {
    if (auto refused = m_host->post(i_message)) {
      m_bridge.received(*refused);
    }
  }

 private:
  void pump(const std::stop_token& i_stop) {
    while (!i_stop.stop_requested()) {
      static_cast<void>(
          m_pending.try_acquire_for(std::chrono::milliseconds(50)));
      for (const auto& batch : m_host->drainFrames(host::MAX_FRAME_BYTES)) {
        m_bridge.received(batch);
      }
    }
  }

  platform::StdFileSystem m_disk;
  host::VirtualFileSystem m_files;
  bridge::RpcBridge m_bridge;
  std::counting_semaphore<> m_pending{0};
  std::unique_ptr<host::HostEngine> m_host;
  std::jthread m_pump;  // last: it uses all the above
};

}  // namespace iv::logcat
