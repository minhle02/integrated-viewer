#include "iv/scrcpy/mirror/MirrorService.h"

#include <memory>
#include <utility>
#include <vector>

#include "DisplayRun.h"
#include "MirrorContext.h"
#include "MirrorRun.h"
#include "PushRun.h"
#include "ShellRun.h"
#include "StreamRun.h"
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
  m_context->wake = m_wake;
}

MirrorService::~MirrorService() {
  std::unique_ptr<MirrorRun> run;
  std::unique_ptr<DisplayRun> display;
  std::unique_ptr<ShellRun> shell;
  std::vector<std::shared_ptr<StreamRun>> streams;
  std::unique_ptr<PushRun> pushes;
  {
    const std::lock_guard lock(m_mutex);
    pushes = std::move(m_pushes);
    run = std::move(m_run);
    display = std::move(m_display);
    shell = std::move(m_shell);
    streams = std::move(m_streams);
  }
  // Their threads tell events, so they end before the rest of this object does,
  // and without the lock.
  for (const auto& stream : streams) {
    stream->end(STREAM_FAULT_NO_DEVICE);
  }
  streams.clear();
  pushes.reset();
  shell.reset();
  display.reset();
  run.reset();
}

void MirrorService::start(const MirrorRequest& i_request) {
  IV_LOG_INFO("starting the mirror of device {}, display {}", i_request.serial,
              i_request.displayId);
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

void MirrorService::shell(const std::string& i_serial,
                          const std::string& i_command) {
  const std::lock_guard lock(m_mutex);
  if (!m_shell) {
    m_shell = std::make_unique<ShellRun>(*m_context);
  }
  m_shell->enqueue(i_serial, i_command);
}

void MirrorService::exec(const std::string& i_serial,
                         const std::string& i_command, const uint64_t i_ticket,
                         const std::chrono::milliseconds i_time) {
  const std::lock_guard lock(m_mutex);
  if (!m_shell) {
    m_shell = std::make_unique<ShellRun>(*m_context);
  }
  m_shell->enqueueExec(i_serial, i_command, i_ticket, i_time);
}

void MirrorService::openStream(const std::string& i_serial,
                               std::shared_ptr<MirrorStream> i_stream,
                               const StreamTarget& i_target) {
  const std::lock_guard lock(m_mutex);
  // Only runs whose threads ended go here: this thread must not wait.
  std::erase_if(m_streams, [](const std::shared_ptr<StreamRun>& i_run) {
    return i_run->finished();
  });
  m_streams.push_back(
      StreamRun::start(*m_context, i_serial, std::move(i_stream), i_target));
}

void MirrorService::push(const std::string& i_serial,
                         std::shared_ptr<MirrorPush> i_push,
                         std::shared_ptr<const base::ByteSource> i_data,
                         const std::string& i_path, const uint32_t i_mode) {
  const std::lock_guard lock(m_mutex);
  if (!m_pushes) {
    m_pushes = std::make_unique<PushRun>(*m_context);
  }
  m_pushes->add(i_serial, std::move(i_push), std::move(i_data), i_path, i_mode);
}

void MirrorService::endDeviceWork() {
  const std::lock_guard lock(m_mutex);
  for (const auto& stream : m_streams) {
    stream->end(STREAM_FAULT_NO_DEVICE);
  }
  if (m_pushes) {
    m_pushes->endAll();
  }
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
