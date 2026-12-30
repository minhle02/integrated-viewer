#include "iv/host/HostEngine.h"

#include <span>
#include <utility>
#include <variant>

#include "iv/base/Log.h"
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

// Takes the rows out of an event that holds them, which is how an event that
// is too large is made smaller.
void withoutRows(logcat::Event& o_event) {
  if (auto* const ready = std::get_if<logcat::RowsReady>(&o_event)) {
    ready->rows.clear();
  } else if (auto* const copy = std::get_if<logcat::CopyReady>(&o_event)) {
    copy->rows.clear();
  } else if (auto* const scan = std::get_if<logcat::ScanDone>(&o_event)) {
    scan->rows.clear();
    scan->tags.clear();
    scan->cut = true;
  }
}

// Adds the events as batches of at most i_maxBytes to o_batches: the whole
// batch if it fits, else each half of it.
void fit(const std::span<logcat::Event> i_events, const uint32_t i_maxBytes,
         std::vector<std::vector<std::byte>>& o_batches) {
  std::vector<std::byte> bytes = logcat::Wire::encode(i_events);
  if (bytes.size() <= i_maxBytes) {
    o_batches.push_back(std::move(bytes));
    return;
  }
  if (i_events.size() > 1U) {
    const size_t half = i_events.size() / 2U;
    fit(i_events.first(half), i_maxBytes, o_batches);
    fit(i_events.subspan(half), i_maxBytes, o_batches);
    return;
  }
  IV_LOG_ERROR(
      "an event of {} bytes is more than a frame of {}: sent without its rows",
      bytes.size(), i_maxBytes);
  withoutRows(i_events.front());
  o_batches.push_back(logcat::Wire::encode(i_events));
}

}  // namespace

HostEngine::Files::Files(VirtualFileSystem& i_files,
                         const HostEngineExtras& i_extras,
                         std::stop_token i_stop)
    : m_files(i_files),
      m_disk(i_extras.disk),
      m_captures(i_extras.captures),
      m_stop(std::move(i_stop)) {}

ports::FileSystem* HostEngine::Files::other(
    const ports::FileRef& i_file) const {
  switch (i_file.volume) {
    case ports::VOLUME_ID_FILES:
      return m_disk;
    case ports::VOLUME_ID_CAPTURES:
      return m_captures;
    default:
      return nullptr;
  }
}

std::expected<std::unique_ptr<ports::ByteSource>, base::Error>
HostEngine::Files::open(const ports::FileRef& i_file) {
  if (ports::FileSystem* const system = other(i_file)) {
    return system->open(i_file);
  }
  if (i_file.volume != ports::VOLUME_ID_HOST) {
    return std::unexpected(notHosts(i_file));
  }
  return m_files.open(i_file.path, m_stop);
}

std::expected<std::string, base::Error> HostEngine::Files::identity(
    const ports::FileRef& i_file) {
  if (ports::FileSystem* const system = other(i_file)) {
    return system->identity(i_file);
  }
  if (i_file.volume != ports::VOLUME_ID_HOST) {
    return std::unexpected(notHosts(i_file));
  }
  return m_files.identity(i_file.path);
}

HostEngine::HostEngine(VirtualFileSystem& i_files, ports::CacheStore* i_caches,
                       const logcat::EngineSettings& i_settings,
                       const uint32_t i_threadCount,
                       std::function<void()> i_wake,
                       const HostEngineExtras& i_extras)
    : m_files(i_files, i_extras, m_stop.get_token()),
      m_pool(i_threadCount),
      m_engine(bridge::LocalBridge::connect(
          logcat::Ports{m_files, m_pool, i_extras.growing, i_caches},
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

std::vector<std::vector<std::byte>> HostEngine::drainFrames(
    const uint32_t i_maxBytes) {
  return frames(drainEvents(), i_maxBytes);
}

std::vector<logcat::Event> HostEngine::drainEvents() {
  return m_engine->drain();
}

std::vector<std::vector<std::byte>> HostEngine::frames(
    std::vector<logcat::Event> i_events, const uint32_t i_maxBytes) {
  std::vector<std::vector<std::byte>> batches;
  if (!i_events.empty()) {
    fit(i_events, i_maxBytes, batches);
  }
  return batches;
}

}  // namespace iv::host
