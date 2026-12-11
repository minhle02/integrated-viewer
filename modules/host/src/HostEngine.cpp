#include "iv/host/HostEngine.h"

#include <utility>

#include "iv/base/PathText.h"
#include "iv/bridge/LocalBridge.h"
#include "iv/logcat/engine/Ports.h"
#include "iv/logcat/wire/Wire.h"

namespace iv::host {
namespace {

base::Error notHosts(const ports::FileRef& i_file) {
  return {base::ERROR_CODE_NOT_FOUND,
          "not a file of the host: " + base::PathText::utf8(i_file.path)};
}

}  // namespace

HostEngine::Files::Files(VirtualFileSystem& i_files, std::stop_token i_stop)
    : m_files(i_files), m_stop(std::move(i_stop)) {}

std::expected<std::unique_ptr<ports::ByteSource>, base::Error>
HostEngine::Files::open(const ports::FileRef& i_file) {
  if (i_file.volume != ports::VOLUME_ID_HOST) {
    return std::unexpected(notHosts(i_file));
  }
  return m_files.open(i_file.path, m_stop);
}

std::expected<std::string, base::Error> HostEngine::Files::identity(
    const ports::FileRef& i_file) {
  if (i_file.volume != ports::VOLUME_ID_HOST) {
    return std::unexpected(notHosts(i_file));
  }
  return m_files.identity(i_file.path);
}

HostEngine::HostEngine(VirtualFileSystem& i_files, ports::CacheStore* i_caches,
                       const logcat::EngineSettings& i_settings,
                       const uint32_t i_threadCount,
                       std::function<void()> i_wake)
    : m_files(i_files, m_stop.get_token()),
      m_pool(i_threadCount),
      // No devices: a server streams from none, and StartStream says so.
      m_engine(bridge::LocalBridge::connect(
          logcat::Ports{m_files, m_pool, nullptr, nullptr, i_caches},
          i_settings, std::move(i_wake))) {}

HostEngine::~HostEngine() {
  m_stop.request_stop();
  m_engine.reset();  // before the pool its tasks run on
  m_pool.shutdown();
}

std::optional<std::vector<std::byte>> HostEngine::post(
    const std::span<const std::byte> i_bytes) {
  auto request = logcat::Wire::decodeRequest(i_bytes);
  if (!request) {
    return logcat::Wire::encode(
        logcat::RequestError{std::nullopt, std::move(request.error())});
  }
  if (auto posted = m_engine->post(std::move(*request)); !posted) {
    return logcat::Wire::encode(posted.error());
  }
  return std::nullopt;
}

std::optional<std::vector<std::byte>> HostEngine::drain() {
  const std::vector<logcat::Event> events = m_engine->drain();
  if (events.empty()) {
    return std::nullopt;
  }
  return logcat::Wire::encode(events);
}

}  // namespace iv::host
