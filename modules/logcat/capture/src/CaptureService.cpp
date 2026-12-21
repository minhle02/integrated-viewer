#include "iv/logcat/capture/CaptureService.h"

#include <algorithm>
#include <iterator>
#include <utility>
#include <variant>

#include "IngestThread.h"
#include "iv/base/Log.h"

namespace iv::logcat {

CaptureService::CaptureService(ports::DeviceService& i_devices,
                               ports::TempFileStore& i_store,
                               std::function<void()> i_wake)
    : m_devices(i_devices), m_store(i_store), m_wake(std::move(i_wake)) {
  m_devices.watch(*this);
}

CaptureService::~CaptureService() {
  m_devices.unwatch(*this);
  // Taken out, and joined without the lock: a thread that ends takes it.
  std::vector<Capture> captures;
  {
    const std::lock_guard lock(m_mutex);
    captures = std::exchange(m_captures, {});
  }
  for (const Capture& capture : captures) {
    capture.ingest->cancel();
  }
}

void CaptureService::start(const StartStream& i_start) {
  IV_LOG_INFO("starting stream for device {}", i_start.serial);
  // Their threads have ended, and are joined without the lock.
  std::vector<Capture> over;
  {
    const std::lock_guard lock(m_mutex);
    for (const Capture& capture : m_captures) {
      capture.ingest->cancel();
    }
    const auto running = std::stable_partition(
        m_captures.begin(), m_captures.end(),
        [](const Capture& i_one) { return !i_one.extent.ended; });
    std::move(running, m_captures.end(), std::back_inserter(over));
    m_captures.erase(running, m_captures.end());

    Capture capture;
    capture.number = ++m_number;
    capture.ticket = i_start.ticket;
    capture.join = i_start.join ? JOIN_STATE_JOINING : JOIN_STATE_NONE;
    // What the thread says waits for the lock, so the capture is there by then.
    // The base is private, so it is converted here, not in make_unique.
    IngestListener& listener = *this;
    capture.ingest = std::make_unique<IngestThread>(
        capture.number, i_start.serial, i_start.join, m_devices, m_store,
        listener);
    m_captures.push_back(std::move(capture));
  }
}

void CaptureService::stop() {
  const std::lock_guard lock(m_mutex);
  if (!m_captures.empty() && !m_captures.back().extent.ended) {
    IV_LOG_INFO("stopping stream, capture {}", m_captures.back().number);
    m_captures.back().ingest->cancel();
  }
}

void CaptureService::retry() { m_devices.retry(); }

std::vector<StreamEvent> CaptureService::drain() {
  const std::lock_guard lock(m_mutex);
  return std::exchange(m_events, {});
}

std::optional<ports::FileExtent> CaptureService::follow(
    const ports::FileRef& i_file, ports::GrowthListener& i_listener) {
  const std::lock_guard lock(m_mutex);
  for (Capture& capture : m_captures) {
    if (capture.file == i_file && !capture.asked) {
      capture.asked = true;
      capture.follower = &i_listener;
      return capture.extent;
    }
  }
  return std::nullopt;
}

void CaptureService::unfollow(ports::GrowthListener& i_listener) {
  const std::lock_guard lock(m_mutex);
  for (Capture& capture : m_captures) {
    if (capture.follower == &i_listener) {
      capture.follower = nullptr;
    }
  }
}

void CaptureService::devicesChanged(const ports::DeviceSnapshot& i_snapshot) {
  {
    const std::lock_guard lock(m_mutex);
    std::erase_if(m_events, [](const StreamEvent& i_event) {
      return std::holds_alternative<DeviceList>(i_event);
    });
    m_events.emplace_back(DeviceList{i_snapshot.devices, i_snapshot.error});
  }
  m_wake();
}

void CaptureService::made(const uint64_t i_capture,
                          const std::filesystem::path& i_path) {
  {
    const std::lock_guard lock(m_mutex);
    Capture* const capture = find(i_capture);
    if (capture == nullptr) {
      return;
    }
    // What the store makes is, to all others, a file of the captures.
    capture->file = {ports::VOLUME_ID_CAPTURES, i_path};
    report(*capture, STREAM_STATUS_STARTING);
  }
  m_wake();
}

void CaptureService::started(const uint64_t i_capture) {
  {
    const std::lock_guard lock(m_mutex);
    Capture* const capture = find(i_capture);
    if (capture == nullptr) {
      return;
    }
    report(*capture, STREAM_STATUS_RUNNING);
  }
  m_wake();
}

void CaptureService::joined(const uint64_t i_capture, const JoinState i_state) {
  {
    const std::lock_guard lock(m_mutex);
    Capture* const capture = find(i_capture);
    if (capture == nullptr) {
      return;
    }
    capture->join = i_state;
    report(*capture, capture->status);
  }
  m_wake();
}

void CaptureService::grew(const uint64_t i_capture,
                          const ports::FileExtent& i_extent) {
  const std::lock_guard lock(m_mutex);
  Capture* const capture = find(i_capture);
  if (capture == nullptr) {
    return;
  }
  capture->extent = i_extent;
  // Told with the lock held, so that unfollow ends it.
  if (capture->follower != nullptr) {
    capture->follower->grew(capture->extent);
  }
}

void CaptureService::ended(const uint64_t i_capture,
                           const ports::FileExtent& i_extent,
                           std::optional<base::Error> i_error) {
  {
    const std::lock_guard lock(m_mutex);
    Capture* const capture = find(i_capture);
    if (capture == nullptr) {
      return;
    }
    capture->extent = i_extent;
    if (capture->follower != nullptr) {
      capture->follower->grew(capture->extent);
    }
    report(*capture, STREAM_STATUS_STOPPED, std::move(i_error));
  }
  m_wake();
}

CaptureService::Capture* CaptureService::find(const uint64_t i_capture) {
  const auto found = std::ranges::find(m_captures, i_capture, &Capture::number);
  return found == m_captures.end() ? nullptr : &*found;
}

void CaptureService::report(Capture& io_capture, const StreamStatus i_status,
                            std::optional<base::Error> i_error) {
  io_capture.status = i_status;
  m_events.emplace_back(StreamChanged{io_capture.ticket, i_status,
                                      std::move(i_error), io_capture.file,
                                      io_capture.join});
}

}  // namespace iv::logcat
