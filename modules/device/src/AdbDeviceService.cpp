#include "iv/device/AdbDeviceService.h"

#include <algorithm>
#include <cstddef>
#include <span>
#include <utility>

#include "iv/adb/DeviceListDecoder.h"
#include "iv/adb/Handshake.h"
#include "iv/adb/ServiceName.h"
#include "iv/base/Log.h"
#include "iv/base/ReadResult.h"

namespace iv::device {
namespace {

constexpr size_t READ_SIZE = 4096U;
// How often a wait for devices comes back, though nothing has changed.
constexpr std::chrono::milliseconds IDLE_WAIT{1000};

// Carries a handshake through on a stream, and returns the bytes that came
// after it.
std::expected<std::vector<std::byte>, base::Error> shake(
    adb::Stream& o_stream, adb::Handshake& o_handshake,
    const std::chrono::milliseconds i_timeout) {
  const auto deadline = std::chrono::steady_clock::now() + i_timeout;
  std::vector<std::byte> buffer(READ_SIZE);
  std::vector<std::byte> rest;
  while (!o_handshake.isDone()) {
    if (!o_handshake.request().empty()) {
      if (auto written = o_stream.write(o_handshake.request()); !written) {
        return std::unexpected(std::move(written.error()));
      }
      o_handshake.requestSent();
    }
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
        deadline - std::chrono::steady_clock::now());
    if (left.count() <= 0) {
      return std::unexpected(
          base::Error{base::ERROR_CODE_IO, "the adb server did not answer"});
    }
    const auto result = o_stream.read(buffer, left);
    if (!result) {
      return std::unexpected(result.error());
    }
    if (result->state == base::READ_STATE_END) {
      return std::unexpected(base::Error{
          base::ERROR_CODE_IO, "the adb server closed the connection"});
    }
    if (result->state == base::READ_STATE_TIMEOUT) {
      continue;  // the deadline is checked above
    }
    std::span<const std::byte> bytes =
        std::span<const std::byte>(buffer).first(result->size);
    while (!bytes.empty() && !o_handshake.isDone()) {
      const auto used = o_handshake.feed(bytes);
      if (!used) {
        return std::unexpected(used.error());
      }
      bytes = bytes.subspan(*used);
      if (!o_handshake.request().empty()) {
        if (auto written = o_stream.write(o_handshake.request()); !written) {
          return std::unexpected(std::move(written.error()));
        }
        o_handshake.requestSent();
      }
    }
    rest.assign(bytes.begin(), bytes.end());
  }
  return rest;
}

// A device's log: what came with the reply, and then the stream.
class LogcatSource final : public ports::LiveSource {
 public:
  LogcatSource(std::unique_ptr<adb::Stream> i_stream,
               std::vector<std::byte> i_first)
      : m_stream(std::move(i_stream)), m_first(std::move(i_first)) {}

  std::expected<base::ReadResult, base::Error> read(
      const std::span<std::byte> o_buffer,
      const std::chrono::milliseconds i_timeout) override {
    if (m_taken < m_first.size()) {
      const size_t count = std::min(o_buffer.size(), m_first.size() - m_taken);
      std::ranges::copy(std::span(m_first).subspan(m_taken, count),
                        o_buffer.begin());
      m_taken += count;
      return base::ReadResult{base::READ_STATE_DATA, count};
    }
    return m_stream->read(o_buffer, i_timeout);
  }

  void cancel() override { m_stream->cancel(); }

 private:
  std::unique_ptr<adb::Stream> m_stream;
  std::vector<std::byte> m_first;
  size_t m_taken = 0U;  // of m_first
};

ports::DeviceStatus statusOf(const std::string& i_state) {
  if (i_state == "device") {
    return ports::DEVICE_STATUS_READY;
  }
  if (i_state == "offline") {
    return ports::DEVICE_STATUS_OFFLINE;
  }
  if (i_state == "unauthorized") {
    return ports::DEVICE_STATUS_UNAUTHORIZED;
  }
  return ports::DEVICE_STATUS_OTHER;
}

ports::DeviceSnapshot snapshotOf(
    const std::vector<adb::DeviceEntry>& i_entries) {
  ports::DeviceSnapshot snapshot;
  snapshot.devices.reserve(i_entries.size());
  for (const adb::DeviceEntry& entry : i_entries) {
    snapshot.devices.push_back(
        ports::Device{entry.serial, statusOf(entry.state)});
  }
  return snapshot;
}

}  // namespace

AdbDeviceService::AdbDeviceService(adb::Transport& i_transport,
                                   ports::ServerLauncher& i_launcher,
                                   const AdbTimes& i_times)
    : m_transport(i_transport), m_launcher(&i_launcher), m_times(i_times) {}

AdbDeviceService::AdbDeviceService(adb::Transport& i_transport,
                                   const AdbTimes& i_times)
    : m_transport(i_transport), m_times(i_times) {}

AdbDeviceService::~AdbDeviceService() {
  {
    const std::lock_guard lock(m_mutex);
    m_stopping = true;
    if (m_watched != nullptr) {
      m_watched->cancel();
    }
  }
  m_wake.notify_all();
}

void AdbDeviceService::watch(ports::DeviceListener& i_listener) {
  const std::lock_guard lock(m_listenerMutex);
  m_listeners.push_back(&i_listener);
  if (m_snapshot) {
    i_listener.devicesChanged(*m_snapshot);
  }
  if (!m_thread.joinable()) {
    m_thread = std::jthread([this] { watchDevices(); });
  }
}

void AdbDeviceService::unwatch(ports::DeviceListener& i_listener) {
  const std::lock_guard lock(m_listenerMutex);
  std::erase(m_listeners, &i_listener);
}

void AdbDeviceService::retry() {
  {
    const std::lock_guard lock(m_mutex);
    m_retry = true;
  }
  m_wake.notify_all();
}

std::expected<std::unique_ptr<ports::LiveSource>, base::Error>
AdbDeviceService::openLogcat(const std::string& i_serial) {
  auto stream = connect(true);
  if (!stream) {
    IV_LOG_WARNING("cannot connect to adb for device {}: {}", i_serial,
                   stream.error().message);
    return std::unexpected(std::move(stream.error()));
  }
  adb::Handshake handshake(
      {adb::ServiceName::transport(i_serial), adb::ServiceName::logcat()});
  auto first = shake(**stream, handshake, m_times.reply);
  if (!first) {
    IV_LOG_WARNING("logcat handshake failed for device {}: {}", i_serial,
                   first.error().message);
    return std::unexpected(std::move(first.error()));
  }
  return std::make_unique<LogcatSource>(std::move(*stream), std::move(*first));
}

std::expected<std::unique_ptr<adb::Stream>, base::Error>
AdbDeviceService::connect(const bool i_mayStart) {
  auto stream = m_transport.open();
  if (stream || !i_mayStart || m_launcher == nullptr) {
    return stream;
  }
  const std::lock_guard lock(m_startMutex);
  // Another thread may have started it while this one waited.
  stream = m_transport.open();
  if (stream) {
    return stream;
  }
  IV_LOG_INFO("starting the adb server");
  if (auto started = m_launcher->startServer(); !started) {
    IV_LOG_WARNING("cannot start the adb server: {}", started.error().message);
    return std::unexpected(std::move(started.error()));
  }
  return m_transport.open();
}

void AdbDeviceService::watchDevices() {
  IV_LOG_DEBUG("device watcher thread starting");
  bool mayStart = true;  // on the first try
  std::chrono::milliseconds pause = m_times.firstPause;
  while (!isStopping()) {
    bool listed = false;
    base::Error error = follow(mayStart, listed);
    if (isStopping()) {
      IV_LOG_DEBUG("device watcher thread ending");
      return;
    }
    if (!error.message.empty()) {
      IV_LOG_WARNING("device watch lost: {}", error.message);
    }
    publish(ports::DeviceSnapshot{{}, std::move(error)});
    if (listed) {
      pause = m_times.firstPause;
    }

    std::unique_lock lock(m_mutex);
    m_wake.wait_for(lock, pause, [this] { return m_stopping || m_retry; });
    mayStart = std::exchange(m_retry, false);
    pause = mayStart ? m_times.firstPause
                     : std::min(pause * 2, m_times.longestPause);
  }
}

base::Error AdbDeviceService::follow(const bool i_mayStart, bool& o_listed) {
  auto stream = connect(i_mayStart);
  if (!stream) {
    return std::move(stream.error());
  }
  if (!hold(**stream)) {
    return {};
  }
  // Stops cancelling the stream before it is destroyed, however this ends.
  const std::unique_ptr<AdbDeviceService, void (*)(AdbDeviceService*)> holding(
      this, [](AdbDeviceService* const i_service) { i_service->release(); });

  adb::Handshake handshake({adb::ServiceName::trackDevices()});
  auto first = shake(**stream, handshake, m_times.reply);
  if (!first) {
    IV_LOG_WARNING("track-devices handshake failed: {}", first.error().message);
    return std::move(first.error());
  }

  adb::DeviceListDecoder decoder;
  std::vector<std::byte> buffer(READ_SIZE);
  std::span<const std::byte> bytes = *first;
  while (!isStopping()) {
    const auto lists = decoder.feed(bytes);
    if (!lists) {
      return lists.error();
    }
    if (*lists) {
      o_listed = true;
      {
        // A retry asked for while all is well means nothing.
        const std::lock_guard lock(m_mutex);
        m_retry = false;
      }
      publish(snapshotOf(**lists));
    }
    const auto result = (*stream)->read(buffer, IDLE_WAIT);
    if (!result) {
      return result.error();
    }
    if (result->state == base::READ_STATE_END) {
      return {base::ERROR_CODE_IO, "the adb server closed the connection"};
    }
    bytes = std::span<const std::byte>(buffer).first(
        result->state == base::READ_STATE_DATA ? result->size : 0U);
  }
  return {};
}

bool AdbDeviceService::hold(adb::Stream& i_stream) {
  const std::lock_guard lock(m_mutex);
  if (m_stopping) {
    return false;
  }
  m_watched = &i_stream;
  return true;
}

void AdbDeviceService::release() {
  const std::lock_guard lock(m_mutex);
  m_watched = nullptr;
}

void AdbDeviceService::publish(ports::DeviceSnapshot i_snapshot) {
  const std::lock_guard lock(m_listenerMutex);
  m_snapshot = std::move(i_snapshot);
  for (ports::DeviceListener* const listener : m_listeners) {
    listener->devicesChanged(*m_snapshot);
  }
}

bool AdbDeviceService::isStopping() {
  const std::lock_guard lock(m_mutex);
  return m_stopping;
}

}  // namespace iv::device
