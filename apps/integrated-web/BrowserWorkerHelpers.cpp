#include "BrowserWorkerHelpers.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "iv/adbdevicejobs/JobStream.h"
#include "iv/platform/BrowserWorker.h"
#include "iv/plugin/helper/JobDeviceStream.h"

namespace iv::scrcpy {

namespace jobs = adbdevicejobs;

// One Worker and its stream. The Worker's messages go into the stream, and the
// bytes that the plugin writes go to the Worker at once.
class BrowserWorkerHelpers::Run final : public platform::BrowserWorkerSink {
 public:
  explicit Run(std::shared_ptr<jobs::JobStream> i_stream)
      : m_stream(std::move(i_stream)) {}
  Run(const Run&) = delete;
  Run& operator=(const Run&) = delete;
  ~Run() override {
    m_stream->setHooks({});  // Lua may hold it longer
    if (m_id != 0U) {
      platform::BrowserWorker::terminate(m_id);
    }
  }

  // Starts the Worker. False: it did not start, and the stream has ended.
  bool start(const plugin::WorkerRequest& i_request,
             const std::function<void()>& i_wake) {
    m_id =
        platform::BrowserWorker::start(*this, i_request.bytes, i_request.args,
                                       i_request.folder, i_request.assets);
    if (m_id == 0U) {
      m_stream->end(
          jobs::STREAM_FAULT_FAILED,
          "the browser did not start the Worker of " + i_request.script);
      return false;
    }
    const uint32_t id = m_id;
    jobs::JobStream* const raw = m_stream.get();
    m_stream->setHooks(
        {.wake = i_wake,
         .cancel = [id] { platform::BrowserWorker::terminate(id); },
         .toSend =
             [id, raw] {
               // A message goes at once: take until nothing waits.
               std::string bytes;
               while (const std::optional<bool> ends = raw->takeToSend(bytes)) {
                 if (!bytes.empty()) {
                   platform::BrowserWorker::post(id, bytes);
                 }
                 if (*ends) {
                   platform::BrowserWorker::endInput(id);
                 }
                 if (bytes.empty() && !*ends) {
                   break;
                 }
                 bytes.clear();
               }
             },
         // A Worker cannot wait: what it posts past the limit is kept.
         .fill = [](bool /*i_full*/) {}});
    m_stream->opened(true);
    return true;
  }

  bool ended() const { return m_stream->state() == jobs::STREAM_STATE_ENDED; }

  void output(const std::span<const std::byte> i_bytes) override {
    static_cast<void>(m_stream->append(jobs::STREAM_OUTPUT_STDOUT, i_bytes));
  }

  void errorLine(const std::string_view i_line) override {
    std::string line(i_line);
    line.push_back('\n');
    static_cast<void>(m_stream->append(jobs::STREAM_OUTPUT_STDERR,
                                       std::as_bytes(std::span(line))));
  }

  void ended(const std::optional<int32_t> i_code,
             const std::string_view i_why) override {
    m_id = 0U;  // the page dropped it
    if (i_code) {
      m_stream->exited(*i_code);
      m_stream->end(jobs::STREAM_FAULT_NONE);
    } else {
      m_stream->end(jobs::STREAM_FAULT_FAILED, std::string(i_why));
    }
  }

 private:
  std::shared_ptr<jobs::JobStream> m_stream;
  uint32_t m_id = 0U;
};

BrowserWorkerHelpers::BrowserWorkerHelpers(std::function<void()> i_wake)
    : m_wake(std::move(i_wake)) {}

BrowserWorkerHelpers::~BrowserWorkerHelpers() = default;

std::shared_ptr<plugin::DeviceStream> BrowserWorkerHelpers::spawn(
    plugin::WorkerRequest i_request) {
  std::erase_if(
      m_runs, [](const std::unique_ptr<Run>& i_run) { return i_run->ended(); });
  if (m_runs.size() >= MOST_RUNNING) {
    return nullptr;
  }
  auto stream = std::make_shared<jobs::JobStream>(
      jobs::JobStreamLimits{.waiting = MOST_WAITING, .toSend = MOST_WAITING});
  auto run = std::make_unique<Run>(stream);
  if (run->start(i_request, m_wake)) {
    m_runs.push_back(std::move(run));
  }
  return std::make_shared<plugin::JobDeviceStream>(std::move(stream));
}

}  // namespace iv::scrcpy
