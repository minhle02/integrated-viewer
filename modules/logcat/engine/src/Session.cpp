#include "Session.h"

#include <exception>
#include <utility>
#include <variant>

#include "iv/base/Log.h"

namespace iv::logcat {

Session::Session(const Ports i_ports, std::shared_ptr<Looper> i_looper,
                 const EngineSettings& i_settings, std::function<void()> i_wake)
    : m_ports(i_ports),
      m_looper(std::move(i_looper)),
      m_settings(i_settings),
      m_outbox(std::move(i_wake)),
      m_layers(std::make_shared<const LayerSet>()),
      m_run(std::make_shared<Run>(m_runNumber, m_paths, m_layers, m_ports,
                                  m_looper, m_outbox, m_settings,
                                  std::nullopt)) {
  if (m_ports.devices != nullptr) {
    m_deviceFeed = std::make_unique<DeviceFeed>(m_looper);
    m_ports.devices->watch(*m_deviceFeed);
  }
}

// Waiting messages hold runs, and runs hold the looper. Quitting frees them.
// The threads of captures are joined as the members are destroyed, and what
// they still say is dropped.
Session::~Session() {
  if (m_deviceFeed) {
    m_ports.devices->unwatch(*m_deviceFeed);
  }
  m_looper->quit();
}

void Session::handle(Message i_message) noexcept {
  try {
    if (auto* const result = std::get_if<WorkerResult>(&i_message)) {
      std::visit(
          [](auto& i_result) {
            // Kept, as the result is moved from.
            const auto owner = i_result.owner;
            try {
              owner->on(std::move(i_result));
            } catch (const std::exception& error) {
              IV_LOG_ERROR("worker result failed: {}", error.what());
              owner->fail({base::ERROR_CODE_UNKNOWN, error.what()});
            }
          },
          *result);
    } else if (auto* const input = std::get_if<LiveInput>(&i_message)) {
      try {
        std::visit([this](auto& i_one) { on(std::move(i_one)); }, *input);
      } catch (const std::exception& error) {
        IV_LOG_ERROR("live input failed: {}", error.what());
        m_run->fail({base::ERROR_CODE_UNKNOWN, error.what()});
      }
    } else {
      try {
        handleRequest(std::move(std::get<Request>(i_message)));
      } catch (const std::exception& error) {
        // A request is about the current run.
        IV_LOG_ERROR("request failed: {}", error.what());
        m_run->fail({base::ERROR_CODE_UNKNOWN, error.what()});
      }
    }
  } catch (...) {
    IV_LOG_FATAL("unrecoverable failure handling a message");
    std::terminate();  // the failure itself cannot be reported
  }
}

std::vector<Event> Session::drain() { return m_outbox.drain(); }

void Session::handleRequest(Request i_request) {
  if (auto* const openFiles = std::get_if<OpenFiles>(&i_request)) {
    closeCapture();
    m_paths = std::move(openFiles->paths);
    reload();
  } else if (std::holds_alternative<CloseSession>(i_request)) {
    closeCapture();
    m_paths.clear();
    reload();
  } else if (auto* const set = std::get_if<SetLayer>(&i_request)) {
    // An empty layer covers every line, whatever was asked.
    const bool shown =
        set->extent == LAYER_EXTENT_SHOWN && !set->filters.empty();
    m_layers = LayerSets::with(
        *m_layers, set->layer, std::move(set->filters),
        shown ? std::optional<uint64_t>(m_run->shownBlocks()) : std::nullopt);
    m_run->setLayer(m_layers);
  } else if (const auto* const stream = std::get_if<StartStream>(&i_request)) {
    startStream(stream->serial);
  } else if (std::holds_alternative<StopStream>(i_request)) {
    stopStream();
  } else if (std::holds_alternative<RetryDevices>(i_request)) {
    if (m_ports.devices != nullptr) {
      m_ports.devices->retry();
    }
  } else if (const auto* const copy = std::get_if<FetchCopy>(&i_request)) {
    m_run->copy(*copy);
  } else {
    m_run->fetch(std::get<FetchRows>(i_request));
  }
}

void Session::reload() {
  IV_LOG_INFO("reloading run {}", m_runNumber + 1U);
  m_layers = LayerSets::forNewLoad(*m_layers);
  std::shared_ptr<Run> next;
  if (m_capture) {
    // A capture is read through the store it was written to, and its cache
    // is kept beside it, as it arrives.
    next = std::make_shared<Run>(
        ++m_runNumber, std::vector{m_capture->path}, m_layers,
        Ports{*m_ports.captures, m_ports.executor, nullptr, nullptr,
              m_ports.caches},
        m_looper, m_outbox, m_settings, m_capture->extent);
  } else {
    next = std::make_shared<Run>(++m_runNumber, m_paths, m_layers, m_ports,
                                 m_looper, m_outbox, m_settings, std::nullopt);
  }
  m_run->detach();
  m_run = std::move(next);
  m_run->start();
}

// It starts a load whatever happens, since the app counts one.
void Session::startStream(const std::string& i_serial) {
  IV_LOG_INFO("starting stream for device {}", i_serial);
  closeCapture();
  m_paths.clear();
  std::optional<base::Error> error;
  std::unique_ptr<ports::TempFile> file;
  if (m_ports.devices == nullptr || m_ports.captures == nullptr) {
    error = base::Error{base::ERROR_CODE_UNKNOWN, "streaming is not available"};
  } else if (auto made = m_ports.captures->create(); made) {
    file = std::move(*made);
  } else {
    error = std::move(made.error());
  }
  if (!file) {
    IV_LOG_ERROR("cannot start stream for device {}: {}", i_serial,
                 error ? error->message : std::string("no temp file"));
    reload();
    m_outbox.publish(
        StreamChanged{m_runNumber, STREAM_STATUS_STOPPED, std::move(error)});
    return;
  }

  const uint64_t number = ++m_captureNumber;
  const uint64_t run = m_runNumber + 1U;  // the load that reload() makes
  const std::filesystem::path path = file->path();
  // What the thread says is handled only after this has returned.
  m_capture =
      Capture{number,
              run,
              path,
              {},
              std::make_unique<IngestThread>(number, i_serial, *m_ports.devices,
                                             std::move(file), m_looper)};
  reload();
  m_outbox.publish(
      StreamChanged{run, STREAM_STATUS_STARTING, std::nullopt, path});
}

void Session::stopStream() {
  if (m_capture && !m_capture->extent.ended && m_capture->ingest) {
    IV_LOG_INFO("stopping stream, capture {}", m_capture->number);
    m_capture->ingest->cancel();
  }
}

void Session::closeCapture() {
  if (!m_capture) {
    return;
  }
  if (!m_capture->extent.ended && m_capture->ingest) {
    m_capture->ingest->cancel();
    // Not waited for: it may still be opening the log.
    m_ending.push_back(std::move(m_capture->ingest));
    m_outbox.publish(StreamChanged{m_capture->run, STREAM_STATUS_STOPPED,
                                   std::nullopt, m_capture->path});
  }
  m_capture.reset();
}

void Session::on(const IngestStarted& i_input) {
  if (const Capture* const capture = shown(i_input.capture)) {
    m_outbox.publish(StreamChanged{capture->run, STREAM_STATUS_RUNNING,
                                   std::nullopt, capture->path});
  }
}

void Session::on(const CaptureGrew& i_input) {
  if (Capture* const capture = shown(i_input.capture)) {
    capture->extent.size = i_input.size;
    m_run->grow(capture->extent);
  }
}

void Session::on(IngestEnded i_input) {
  Capture* const capture = shown(i_input.capture);
  if (capture == nullptr) {
    // The thread has ended, so this does not wait.
    std::erase_if(m_ending, [&i_input](const auto& i_thread) {
      return i_thread->capture() == i_input.capture;
    });
    return;
  }
  capture->extent = CaptureExtent{i_input.size, true};
  capture->ingest.reset();
  m_run->grow(capture->extent);
  m_outbox.publish(StreamChanged{capture->run, STREAM_STATUS_STOPPED,
                                 std::move(i_input.error), capture->path});
}

void Session::on(DevicesChanged i_input) {
  m_outbox.publish(DeviceList{std::move(i_input.snapshot.devices),
                              std::move(i_input.snapshot.error)});
}

// Of a run that was replaced, it is dropped.
void Session::on(JournalGrew i_input) {
  if (m_run->number() == i_input.run) {
    m_run->on(std::move(i_input));
  }
}

void Session::on(WriterGone i_input) {
  if (m_run->number() == i_input.run) {
    m_run->on(std::move(i_input));
  }
}

Session::Capture* Session::shown(const uint64_t i_number) {
  if (m_capture && m_capture->number == i_number) {
    return &*m_capture;
  }
  return nullptr;
}

}  // namespace iv::logcat
