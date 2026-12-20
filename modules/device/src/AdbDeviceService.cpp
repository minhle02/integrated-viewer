#include "iv/device/AdbDeviceService.h"

#include <algorithm>
#include <cstddef>
#include <span>
#include <utility>

#include "AdbConnect.h"
#include "Shake.h"
#include "StreamChannel.h"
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
  auto first = Shake::run(**stream, handshake, m_times.reply);
  if (!first) {
    IV_LOG_WARNING("logcat handshake failed for device {}: {}", i_serial,
                   first.error().message);
    return std::unexpected(std::move(first.error()));
  }
  return std::make_unique<StreamChannel>(std::move(*stream), std::move(*first));
}

std::expected<std::unique_ptr<adb::Stream>, base::Error>
AdbDeviceService::connect(const bool i_mayStart) {
  return AdbConnect::open(m_transport, m_launcher, m_startMutex, i_mayStart);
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
  auto first = Shake::run(**stream, handshake, m_times.reply);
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
