#include "iv/platform/BrowserTransport.h"

#include <emscripten/threading.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>

#include "BrowserCall.h"

// In BrowserAdb.js. All run on the main thread.
extern "C" {

int32_t ivWebAdbOffered();
// Answers with the number of the stream.
void ivWebAdbOpen(const double i_patienceMs, em_proxying_ctx* const i_context,
                  double* const o_value, char* const o_error);
// Answers with the count of bytes read, or one of the READ_ANSWER values.
void ivWebAdbRead(const uint32_t i_stream, void* const o_target,
                  const uint32_t i_length, const double i_timeoutMs,
                  em_proxying_ctx* const i_context, double* const o_value,
                  char* const o_error);
void ivWebAdbWrite(const uint32_t i_stream, const void* const i_source,
                   const uint32_t i_length, const double i_patienceMs,
                   em_proxying_ctx* const i_context, double* const o_value,
                   char* const o_error);
void ivWebAdbCancel(const uint32_t i_stream);
void ivWebAdbForget(const uint32_t i_stream);

}  // extern "C"

namespace iv::platform {
namespace {

// What BrowserAdb.js answers a read with, when it has no bytes.
constexpr double READ_ANSWER_END = 0.0;
constexpr double READ_ANSWER_TIMEOUT = -1.0;

class BrowserStream final : public adb::Stream {
 public:
  BrowserStream(const uint32_t i_stream,
                const std::chrono::milliseconds i_writePatience,
                emscripten::ProxyingQueue& o_queue)
      : m_stream(i_stream),
        m_writePatience(i_writePatience),
        m_queue(o_queue) {}
  BrowserStream(const BrowserStream&) = delete;
  BrowserStream& operator=(const BrowserStream&) = delete;
  ~BrowserStream() override { post(ivWebAdbForget); }

  std::expected<base::ReadResult, base::Error> read(
      const std::span<std::byte> o_buffer,
      const std::chrono::milliseconds i_timeout) override {
    if (m_cancelled) {
      return base::ReadResult{base::READ_STATE_END, 0U};
    }
    if (o_buffer.empty()) {
      return base::ReadResult{base::READ_STATE_TIMEOUT, 0U};
    }
    const auto answer = BrowserCall::make(
        m_queue, emscripten_main_runtime_thread_id(),
        [this, o_buffer, i_timeout](const BrowserCall::Answer& i_answer) {
          ivWebAdbRead(m_stream, o_buffer.data(),
                       static_cast<uint32_t>(o_buffer.size()),
                       static_cast<double>(i_timeout.count()), i_answer.context,
                       i_answer.value, i_answer.error);
        });
    if (m_cancelled) {
      return base::ReadResult{base::READ_STATE_END, 0U};
    }
    if (!answer) {
      return std::unexpected(answer.error());
    }
    if (*answer == READ_ANSWER_END) {
      return base::ReadResult{base::READ_STATE_END, 0U};
    }
    if (*answer == READ_ANSWER_TIMEOUT) {
      return base::ReadResult{base::READ_STATE_TIMEOUT, 0U};
    }
    return base::ReadResult{base::READ_STATE_DATA,
                            static_cast<size_t>(*answer)};
  }

  std::expected<void, base::Error> write(
      const std::span<const std::byte> i_bytes) override {
    if (m_cancelled) {
      return std::unexpected(
          base::Error{base::ERROR_CODE_IO, "the connection was cancelled"});
    }
    if (i_bytes.empty()) {
      return {};
    }
    const auto answer = BrowserCall::make(
        m_queue, emscripten_main_runtime_thread_id(),
        [this, i_bytes](const BrowserCall::Answer& i_answer) {
          ivWebAdbWrite(m_stream, i_bytes.data(),
                        static_cast<uint32_t>(i_bytes.size()),
                        static_cast<double>(m_writePatience.count()),
                        i_answer.context, i_answer.value, i_answer.error);
        });
    if (!answer) {
      return std::unexpected(answer.error());
    }
    return {};
  }

  void cancel() override {
    if (!m_cancelled.exchange(true)) {
      post(ivWebAdbCancel);
    }
  }

 private:
  // Has the main thread call i_function for this stream, without waiting.
  void post(void (*const i_function)(uint32_t)) {
    m_queue.proxyAsync(emscripten_main_runtime_thread_id(),
                       [i_function, stream = m_stream] { i_function(stream); });
  }

  uint32_t m_stream;  // its number in the page's table
  std::chrono::milliseconds m_writePatience;
  emscripten::ProxyingQueue& m_queue;
  std::atomic<bool> m_cancelled{false};
};

}  // namespace

BrowserTransport::BrowserTransport(const BrowserTimes& i_times)
    : m_times(i_times) {}

bool BrowserTransport::isOffered() { return ivWebAdbOffered() != 0; }

std::expected<std::unique_ptr<adb::Stream>, base::Error>
BrowserTransport::open() {
  const auto answer = BrowserCall::make(
      m_queue, emscripten_main_runtime_thread_id(),
      [this](const BrowserCall::Answer& i_answer) {
        ivWebAdbOpen(static_cast<double>(m_times.open.count()),
                     i_answer.context, i_answer.value, i_answer.error);
      });
  if (!answer) {
    return std::unexpected(answer.error());
  }
  return std::make_unique<BrowserStream>(static_cast<uint32_t>(*answer),
                                         m_times.write, m_queue);
}

}  // namespace iv::platform
