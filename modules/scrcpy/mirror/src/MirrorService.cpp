#include "iv/scrcpy/mirror/MirrorService.h"

#include <utility>

#include "DisplayRun.h"
#include "MirrorContext.h"
#include "MirrorRun.h"
#include "iv/base/Log.h"

namespace iv::scrcpy {

MirrorService::MirrorService(ports::DeviceLink& i_link,
                             ports::VideoSink* const i_sink,
                             std::vector<std::byte> i_server,
                             std::function<void()> i_wake,
                             const MirrorTimes& i_times)
    : m_server(std::move(i_server)),
      m_wake(std::move(i_wake)),
      m_context(std::make_unique<MirrorContext>()) {
  m_context->link = &i_link;
  m_context->sink = i_sink;
  m_context->server = &m_server;
  m_context->times = i_times;
  m_context->emit = [this](MirrorEvent i_event) { emit(std::move(i_event)); };
  m_context->isPushed = [this](const std::string& i_serial) {
    const std::lock_guard lock(m_pushMutex);
    return m_pushed == i_serial;
  };
  m_context->setPushed = [this](const std::string& i_serial) {
    const std::lock_guard lock(m_pushMutex);
    m_pushed = i_serial;
  };
}

MirrorService::~MirrorService() {
  std::unique_ptr<MirrorRun> run;
  std::unique_ptr<DisplayRun> display;
  {
    const std::lock_guard lock(m_mutex);
    run = std::move(m_run);
    display = std::move(m_display);
  }
  // Their threads tell events, so they end before the rest of this object does,
  // and without the lock.
  display.reset();
  run.reset();
}

void MirrorService::start(const MirrorRequest& i_request) {
  IV_LOG_INFO("starting the mirror of device {}, display {}", i_request.serial,
              i_request.displayId);
  {
    // A mirror may remove the server file when it ends.
    const std::lock_guard lock(m_pushMutex);
    m_pushed.reset();
  }
  const std::lock_guard lock(m_mutex);
  if (m_run) {
    m_run->requestStop();
  }
  // The new run waits for the old one: this call does not.
  m_run = std::make_unique<MirrorRun>(*m_context, i_request, std::move(m_run));
}

void MirrorService::stop() {
  const std::lock_guard lock(m_mutex);
  if (m_run) {
    IV_LOG_INFO("stopping the mirror");
    m_run->requestStop();
  }
}

void MirrorService::send(ControlMessage i_message) {
  const std::lock_guard lock(m_mutex);
  if (m_run) {
    m_run->enqueue(std::move(i_message));
  }
}

void MirrorService::listDisplays(const std::string& i_serial,
                                 const uint64_t i_ticket) {
  const std::lock_guard lock(m_mutex);
  m_display = std::make_unique<DisplayRun>(*m_context, i_serial, i_ticket,
                                           std::move(m_display));
}

std::vector<MirrorEvent> MirrorService::drain() {
  const std::lock_guard lock(m_eventMutex);
  return std::exchange(m_events, {});
}

void MirrorService::emit(MirrorEvent i_event) {
  {
    const std::lock_guard lock(m_eventMutex);
    m_events.push_back(std::move(i_event));
  }
  m_wake();
}

}  // namespace iv::scrcpy
