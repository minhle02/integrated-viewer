#include "iv/logcat/capture/CaptureService.h"

#include <algorithm>
#include <utility>
#include <variant>

#include "iv/base/Log.h"
#include "iv/mvu/Overloaded.h"

namespace iv::logcat {

CaptureService::CaptureService(io::Router& o_router,
                               ports::DeviceService& i_devices,
                               ports::TempFileStore& i_store,
                               std::function<void()> i_wake)
    : m_router(o_router),
      m_devices(i_devices),
      m_wake(std::move(i_wake)),
      m_news([this] { publish(); }),
      m_ingest(o_router.add<IngestUpdate>(
          m_news, [&i_store](io::Reply<IngestMsg> i_self) {
            return IngestUpdate::initial(std::move(i_self), i_store,
                                         REPLY_PATIENCE);
          })) {
  m_devices.watch(*this);
}

CaptureService::~CaptureService() { m_devices.unwatch(*this); }

void CaptureService::start(const StartStream& i_start) {
  IV_LOG_INFO("starting stream for device {}", i_start.serial);
  uint32_t number = 0U;
  {
    const std::lock_guard lock(m_mutex);
    // Each stream ends the one before.
    for (const Capture& capture : m_captures) {
      m_router.post(m_ingest, CancelIngest{capture.number});
    }
    std::erase_if(m_captures,
                  [](const Capture& i_one) { return i_one.extent.ended; });
    Capture capture;
    capture.number = ++m_number;
    capture.ticket = i_start.ticket;
    capture.join = i_start.join ? JOIN_STATE_JOINING : JOIN_STATE_NONE;
    number = capture.number;
    m_captures.push_back(std::move(capture));
  }
  m_router.post(m_ingest, StartIngest{number, i_start.serial, i_start.join});
}

void CaptureService::stop() {
  const std::lock_guard lock(m_mutex);
  if (!m_captures.empty() && !m_captures.back().extent.ended) {
    IV_LOG_INFO("stopping stream, capture {}", m_captures.back().number);
    m_router.post(m_ingest, CancelIngest{m_captures.back().number});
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

void CaptureService::publish() {
  bool wake = false;
  {
    const std::lock_guard lock(m_mutex);
    for (IngestNews& news : m_news.drain()) {
      wake = std::visit(
                 mvu::Overloaded{
                     [this](const IngestMade& i_one) { return made(i_one); },
                     [this](const IngestStarted& i_one) {
                       return started(i_one);
                     },
                     [this](const IngestJoined& i_one) {
                       return joined(i_one);
                     },
                     [this](const IngestGrew& i_one) { return grew(i_one); },
                     [this](IngestEnded& i_one) { return ended(i_one); },
                 },
                 news) ||
             wake;
    }
  }
  if (wake) {
    m_wake();
  }
}

bool CaptureService::made(const IngestMade& i_made) {
  Capture* const capture = find(i_made.capture);
  if (capture == nullptr) {
    return false;
  }
  // What the store makes is, to all others, a file of the captures.
  capture->file = {ports::VOLUME_ID_CAPTURES, i_made.path};
  report(*capture, STREAM_STATUS_STARTING);
  return true;
}

bool CaptureService::started(const IngestStarted& i_started) {
  Capture* const capture = find(i_started.capture);
  if (capture == nullptr) {
    return false;
  }
  report(*capture, STREAM_STATUS_RUNNING);
  return true;
}

bool CaptureService::joined(const IngestJoined& i_joined) {
  Capture* const capture = find(i_joined.capture);
  if (capture == nullptr) {
    return false;
  }
  capture->join = i_joined.state;
  report(*capture, capture->status);
  return true;
}

bool CaptureService::grew(const IngestGrew& i_grew) {
  Capture* const capture = find(i_grew.capture);
  if (capture == nullptr) {
    return false;
  }
  capture->extent = i_grew.extent;
  // Told with the lock held, so that unfollow ends it.
  if (capture->follower != nullptr) {
    capture->follower->grew(capture->extent);
  }
  return false;
}

bool CaptureService::ended(IngestEnded& o_ended) {
  Capture* const capture = find(o_ended.capture);
  if (capture == nullptr) {
    return false;
  }
  capture->extent = o_ended.extent;
  if (capture->follower != nullptr) {
    capture->follower->grew(capture->extent);
  }
  report(*capture, STREAM_STATUS_STOPPED, std::move(o_ended.error));
  return true;
}

CaptureService::Capture* CaptureService::find(const uint32_t i_capture) {
  const auto found = std::ranges::find(m_captures, i_capture, &Capture::number);
  return found == m_captures.end() ? nullptr : &*found;
}

void CaptureService::report(Capture& o_capture, const StreamStatus i_status,
                            std::optional<base::Error> i_error) {
  o_capture.status = i_status;
  m_events.emplace_back(StreamChanged{o_capture.ticket, i_status,
                                      std::move(i_error), o_capture.file,
                                      o_capture.join});
}

}  // namespace iv::logcat
