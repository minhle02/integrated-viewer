#include "iv/host/HostProgram.h"

#include <cstdio>
#include <filesystem>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/base/LogHandler.h"
#include "iv/base/PathText.h"
#include "iv/host/FrameLogHandler.h"
#include "iv/host/VirtualFileWire.h"
#include "iv/logcat/engine/EngineSettings.h"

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

}  // namespace

HostProgram::HostProgram(ports::PipeIn& i_in, ports::PipeOut& i_out,
                         const HostPorts i_ports,
                         const HostSettings& i_settings)
    : m_in(i_in), m_out(i_out), m_ports(i_ports), m_settings(i_settings) {}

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
  {
    const std::scoped_lock lock(m_pumpMutex);
    m_engine = std::make_unique<HostEngine>(
        *m_files, m_ports.caches, logcat::EngineSettings{},
        std::max(m_settings.threads, 1U), [this] { pump(); }, m_ports.disk);
  }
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
  for (std::vector<std::byte>& batch :
       m_engine->drainFrames(m_settings.maxFrameBytes)) {
    m_writer->send(FRAME_KIND_ENGINE_MESSAGE, std::move(batch));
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

}  // namespace iv::host
