#include "iv/host/HostProgram.h"

#include <cstdio>
#include <filesystem>
#include <stop_token>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/base/LogHandler.h"
#include "iv/base/PathText.h"
#include "iv/host/FrameLogHandler.h"
#include "iv/host/VirtualFileWire.h"
#include "iv/logcat/engine/EngineSettings.h"
#include "iv/logcat/wire/StreamWire.h"

namespace iv::host {
namespace {

// A name as the wire has it: UTF-8, with '/' between its parts.
std::string wireName(const std::filesystem::path& i_name) {
  const std::u8string text = i_name.generic_u8string();
  return {text.begin(), text.end()};
}

// What the host's messages say, done to the files.
struct FilesApplier {
  VirtualFileSystem& files;

  void operator()(const FileAdded& i_added) const {
    files.add(base::PathText::fromUtf8(i_added.name),
              ServedFile{base::PathText::fromUtf8(i_added.diskPath),
                         i_added.identity});
  }
  void operator()(const FileCompleted& i_done) const {
    files.complete(base::PathText::fromUtf8(i_done.name));
  }
  void operator()(const FileFailed& i_failed) const {
    files.fail(base::PathText::fromUtf8(i_failed.name),
               base::Error{base::ERROR_CODE_IO, i_failed.why});
  }
  void operator()(const FileRemoved& i_removed) const {
    files.remove(base::PathText::fromUtf8(i_removed.name));
  }
  void operator()(const FileWanted& i_wanted) const {
    // It is the host that is waited for, and not the other way round.
    IV_LOG_WARNING("the host asked for {}: skipped", i_wanted.name);
  }
};

// What the app's requests do to the streams.
struct StreamsApplier {
  logcat::Streamer& streams;

  void operator()(const logcat::StartStream& i_start) const {
    streams.start(i_start);
  }
  void operator()(const logcat::StopStream&) const { streams.stop(); }
  void operator()(const logcat::RetryDevices&) const { streams.retry(); }
};

// What a program that was not asked to stream answers, so that the app shows
// why and does not wait.
struct StreamsRefuser {
  FrameWriter& writer;

  static base::Error why() {
    return {base::ERROR_CODE_NOT_FOUND, "this program streams nothing"};
  }
  void send(const logcat::StreamEvent& i_event) const {
    writer.send(FRAME_KIND_STREAM_MESSAGE, logcat::StreamWire::encode(i_event));
  }
  void operator()(const logcat::StartStream& i_start) const {
    logcat::StreamChanged stopped;
    stopped.ticket = i_start.ticket;
    stopped.status = logcat::STREAM_STATUS_STOPPED;
    stopped.error = why();
    send(stopped);
  }
  void operator()(const logcat::StopStream&) const {}
  void operator()(const logcat::RetryDevices&) const {
    send(logcat::DeviceList{{}, why()});
  }
};

}  // namespace

HostProgram::HostProgram(ports::PipeIn& i_in, ports::PipeOut& i_out,
                         const HostPorts i_ports,
                         const HostSettings& i_settings)
    : m_in(i_in),
      m_out(i_out),
      m_ports(i_ports),
      m_settings(i_settings),
      m_pacer(i_settings.progressInterval) {}

int HostProgram::run() {
  const std::shared_ptr<base::LogHandler> before = base::LogHandler::get();

  m_writer = std::make_shared<FrameWriter>(
      m_out,
      [this](const base::Error& i_why) {
        // The pipe is what logs go through, so this one cannot.
        std::fprintf(stderr, "[FATAL] cannot write to the host: %s\n",
                     i_why.message.c_str());
        finish(1);
      },
      FrameWriterLimits{.maxPayload = m_settings.maxFrameBytes});
  base::LogHandler::setHandler(
      std::make_shared<FrameLogHandler>(m_writer, m_settings.logLevel));

  m_files = std::make_unique<VirtualFileSystem>(m_settings.openTimeout);
  m_files->onOpen([this](const std::filesystem::path& i_name) {
    m_writer->send(FRAME_KIND_VIRTUAL_FILE_MESSAGE,
                   VirtualFileWire::encode(FileWanted{wireName(i_name)}));
  });
  // The streams first: the engine follows their files.
  if (m_ports.streams.devices != nullptr &&
      m_ports.streams.captures != nullptr && m_ports.streams.loop != nullptr) {
    auto streams = std::make_unique<logcat::CaptureService>(
        m_ports.streams.loop->router(), *m_ports.streams.devices,
        *m_ports.streams.captures, [this] { pumpStreams(); });
    {
      const std::scoped_lock lock(m_streamMutex);
      m_streams = std::move(streams);
    }
    m_ports.streams.loop->start();
  }
  m_pacing =
      std::jthread([this](const std::stop_token& i_stop) { pace(i_stop); });
  {
    const std::scoped_lock lock(m_pumpMutex);
    m_engine = std::make_unique<HostEngine>(
        *m_files, m_ports.caches, logcat::EngineSettings{},
        std::max(m_settings.threads, 1U), [this] { pump(); },
        HostEngineExtras{.disk = m_ports.disk,
                         .captures = m_ports.streams.captures,
                         .growing = m_streams.get()});
  }
  pumpStreams();  // what came before it could be sent
  // Last, so that nothing comes before what handles it.
  m_loop = std::make_unique<ReadLoop>(
      m_in, [this](Frame i_frame) { onFrame(std::move(i_frame)); },
      [this](const std::optional<base::Error>& i_why) { onEnd(i_why); },
      m_settings.maxFrameBytes);

  int code = 0;
  {
    std::unique_lock lock(m_mutex);
    m_finished.wait(lock, [this] { return m_code.has_value(); });
    code = m_code.value_or(1);
  }

  // In order: nothing more is read, the engine stops (an open that waits gives
  // up), then what is queued is written if the pipe still takes it.
  m_loop.reset();
  std::unique_ptr<HostEngine> engine;
  {
    const std::scoped_lock lock(m_pumpMutex);
    engine = std::move(m_engine);
  }
  engine.reset();
  // Progress that still waits is not sent: the program is ending.
  m_pacing.request_stop();
  m_pacing.join();
  // After the engine, which follows the files it writes. The loop stops first,
  // and no lock is held while it does: it may be telling news.
  std::unique_ptr<logcat::CaptureService> streams;
  {
    const std::scoped_lock lock(m_streamMutex);
    streams = std::move(m_streams);
  }
  if (streams) {
    m_ports.streams.loop->shutdown();
  }
  streams.reset();
  m_files.reset();
  m_writer->finish();
  base::LogHandler::setHandler(before);
  m_writer.reset();
  return code;
}

void HostProgram::finish(const int i_code) {
  {
    const std::scoped_lock lock(m_mutex);
    if (m_code) {
      return;
    }
    m_code = i_code;
  }
  m_finished.notify_all();
}

void HostProgram::onEnd(const std::optional<base::Error>& i_why) {
  if (i_why) {
    IV_LOG_ERROR("the host's pipe failed: {}", i_why->message);
    finish(1);
  } else {
    finish(0);
  }
}

void HostProgram::pump() {
  const std::scoped_lock lock(m_pumpMutex);
  if (!m_engine) {
    return;  // the program is ending
  }
  std::vector<logcat::Event> sending =
      m_pacer.take(m_engine->drainEvents(), ProgressPacer::Clock::now());
  for (std::vector<std::byte>& batch :
       HostEngine::frames(std::move(sending), m_settings.maxFrameBytes)) {
    m_writer->send(FRAME_KIND_ENGINE_MESSAGE, std::move(batch));
  }
  setDue(m_pacer.due());
}

void HostProgram::setDue(
    const std::optional<ProgressPacer::Clock::time_point> i_due) {
  {
    const std::scoped_lock lock(m_dueMutex);
    if (m_due == i_due) {
      return;
    }
    m_due = i_due;
  }
  m_dueChanged.notify_all();
}

void HostProgram::pace(const std::stop_token& i_stop) {
  std::unique_lock lock(m_dueMutex);
  while (!i_stop.stop_requested()) {
    if (!m_due) {
      m_dueChanged.wait(lock, i_stop, [this] { return m_due.has_value(); });
      continue;
    }
    const ProgressPacer::Clock::time_point due = *m_due;
    const bool changed = m_dueChanged.wait_until(
        lock, i_stop, due, [this, due] { return m_due != due; });
    if (changed || i_stop.stop_requested()) {
      continue;
    }
    m_due.reset();
    // pump takes the pump's lock, then this one.
    lock.unlock();
    pump();
    lock.lock();
  }
}

void HostProgram::pumpStreams() {
  const std::scoped_lock lock(m_streamMutex);
  if (!m_streams) {
    return;  // not yet, or the program is ending
  }
  for (const logcat::StreamEvent& event : m_streams->drain()) {
    m_writer->send(FRAME_KIND_STREAM_MESSAGE,
                   logcat::StreamWire::encode(event));
  }
}

void HostProgram::onFrame(Frame i_frame) {
  switch (i_frame.kind) {
    case FRAME_KIND_ENGINE_MESSAGE:
      // A request that is refused is answered; one that is taken is not.
      if (auto refusal = m_engine->post(i_frame.payload)) {
        m_writer->send(FRAME_KIND_ENGINE_MESSAGE, std::move(*refusal));
      }
      break;
    case FRAME_KIND_VIRTUAL_FILE_MESSAGE:
      onFilesMessage(i_frame);
      break;
    case FRAME_KIND_STREAM_MESSAGE:
      onStreamMessage(i_frame);
      break;
    case FRAME_KIND_LOG_MESSAGE:
      IV_LOG_WARNING("a log frame came from the host: skipped");
      break;
    default:
      IV_LOG_WARNING("a frame of kind {} is not known: skipped", i_frame.kind);
      break;
  }
}

void HostProgram::onFilesMessage(const Frame& i_frame) {
  const auto message = VirtualFileWire::decode(i_frame.payload);
  if (!message) {
    IV_LOG_FATAL("the host sent a wrong message about files: {}",
                 message.error().message);
    finish(1);
    return;
  }
  std::visit(FilesApplier{*m_files}, *message);
}

void HostProgram::onStreamMessage(const Frame& i_frame) {
  const auto message = logcat::StreamWire::decode(i_frame.payload);
  const auto* const request =
      message ? std::get_if<logcat::StreamRequest>(&*message) : nullptr;
  if (request == nullptr) {
    IV_LOG_FATAL(
        "the host sent a wrong message about streams: {}",
        message ? std::string("news, not a request") : message.error().message);
    finish(1);
    return;
  }
  // m_streams is set before this thread starts, and let go after it ends.
  if (m_streams) {
    std::visit(StreamsApplier{*m_streams}, *request);
  } else {
    std::visit(StreamsRefuser{*m_writer}, *request);
  }
}

}  // namespace iv::host
