#include "iv/bridge/RemoteStreamer.h"

#include <iterator>
#include <utility>
#include <variant>

#include "iv/logcat/wire/StreamWire.h"

namespace iv::bridge {
namespace {

base::Error lost(const std::string& i_why) {
  return {base::ERROR_CODE_IO,
          "the connection to the streams was lost: " + i_why};
}

}  // namespace

RemoteStreamer::RemoteStreamer(ports::ByteLink& i_link,
                               std::function<void()> i_wake)
    : m_link(i_link), m_wake(std::move(i_wake)) {}

void RemoteStreamer::start(const std::string& i_serial,
                           const uint64_t i_ticket) {
  {
    const std::scoped_lock lock(m_mutex);
    if (m_closed) {
      return;
    }
    logcat::StreamChanged asked;
    asked.ticket = i_ticket;
    m_live = asked;
  }
  send(logcat::StartStream{i_serial, i_ticket});
}

void RemoteStreamer::stop() { send(logcat::StopStream{}); }

void RemoteStreamer::retry() { send(logcat::RetryDevices{}); }

void RemoteStreamer::send(const logcat::StreamRequest& i_request) {
  {
    const std::scoped_lock lock(m_mutex);
    if (m_closed) {
      return;
    }
  }
  // Without the lock: a link may hand an answer back before it returns.
  m_link.send(logcat::StreamWire::encode(i_request));
}

std::vector<logcat::StreamEvent> RemoteStreamer::drain() {
  std::vector<logcat::StreamEvent> events;
  {
    const std::scoped_lock lock(m_mutex);
    events = std::exchange(m_events, {});
  }
  // Of DeviceList only the newest: go from the end, and keep the first seen.
  std::vector<logcat::StreamEvent> kept;
  kept.reserve(events.size());
  bool seenList = false;
  for (auto event = events.rbegin(); event != events.rend(); ++event) {
    if (std::holds_alternative<logcat::DeviceList>(*event)) {
      if (seenList) {
        continue;
      }
      seenList = true;
    }
    kept.push_back(std::move(*event));
  }
  return {std::make_move_iterator(kept.rbegin()),
          std::make_move_iterator(kept.rend())};
}

void RemoteStreamer::received(const std::span<const std::byte> i_message) {
  auto decoded = logcat::StreamWire::decode(i_message);
  {
    const std::scoped_lock lock(m_mutex);
    if (m_closed) {
      return;
    }
    auto* const event =
        decoded ? std::get_if<logcat::StreamEvent>(&decoded.value()) : nullptr;
    if (event == nullptr) {
      close("the streams sent what is not news: " +
            (decoded ? std::string("a request") : decoded.error().message));
    } else {
      if (const auto* const changed =
              std::get_if<logcat::StreamChanged>(event)) {
        if (m_live && m_live->ticket == changed->ticket) {
          if (changed->status == logcat::STREAM_STATUS_STOPPED) {
            m_live.reset();
          } else {
            m_live = *changed;
          }
        }
      }
      m_events.push_back(std::move(*event));
    }
  }
  m_wake();
}

void RemoteStreamer::closed(const std::string& i_why) {
  {
    const std::scoped_lock lock(m_mutex);
    if (m_closed) {
      return;
    }
    close(i_why);
  }
  m_wake();
}

void RemoteStreamer::close(const std::string& i_why) {
  m_closed = true;
  m_events.emplace_back(logcat::DeviceList{{}, lost(i_why)});
  if (m_live) {
    logcat::StreamChanged stopped = *m_live;
    stopped.status = logcat::STREAM_STATUS_STOPPED;
    stopped.error = lost(i_why);
    m_events.emplace_back(std::move(stopped));
    m_live.reset();
  }
}

}  // namespace iv::bridge
