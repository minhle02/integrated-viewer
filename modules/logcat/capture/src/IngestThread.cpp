#include "IngestThread.h"

#include <algorithm>
#include <chrono>
#include <exception>
#include <utility>
#include <vector>

#include "iv/base/Log.h"
#include "iv/base/ReadResult.h"
#include "iv/logcat/core/LineAssembler.h"

namespace iv::logcat {
namespace {

constexpr size_t READ_SIZE = size_t{64} << 10U;
constexpr std::chrono::milliseconds PUBLISH_EVERY{100};
// With this much waiting, it is written without waiting for the time.
constexpr size_t PUBLISH_SIZE = size_t{1} << 20U;
// How long a read waits when there is nothing left to write.
constexpr std::chrono::milliseconds IDLE_WAIT{1000};

}  // namespace

IngestThread::IngestThread(const uint64_t i_capture, std::string i_serial,
                           ports::DeviceService& i_devices,
                           ports::CaptureStore& i_store,
                           IngestListener& i_listener)
    : m_capture(i_capture),
      m_serial(std::move(i_serial)),
      m_devices(i_devices),
      m_store(i_store),
      m_listener(i_listener) {
  m_thread = std::jthread([this] { run(); });
}

IngestThread::~IngestThread() { cancel(); }

void IngestThread::cancel() {
  const std::lock_guard lock(m_mutex);
  m_cancelled = true;
  if (m_source != nullptr) {
    m_source->cancel();
  }
}

void IngestThread::run() noexcept {
  IV_LOG_DEBUG("ingest thread starting, capture {}, device {}", m_capture,
               m_serial);
  try {
    std::optional<base::Error> error;
    try {
      error = ingest();
    } catch (const std::exception& failure) {
      IV_LOG_ERROR("ingest failed, capture {}: {}", m_capture, failure.what());
      error = base::Error{base::ERROR_CODE_UNKNOWN, failure.what()};
    }
    // Before the news, so that an empty file is gone by then.
    m_file.reset();
    IV_LOG_DEBUG("ingest thread ending, capture {}, {} bytes written",
                 m_capture, m_size);
    m_listener.ended(m_capture, {m_size, true}, std::move(error));
  } catch (...) {
    IV_LOG_FATAL("unrecoverable failure in ingest thread, capture {}",
                 m_capture);
    std::terminate();  // the failure itself cannot be reported
  }
}

std::optional<base::Error> IngestThread::ingest() {
  // Made even if a stop is asked for already: every stream has a file.
  auto file = m_store.create();
  if (!file) {
    IV_LOG_ERROR("cannot make a file, capture {}: {}", m_capture,
                 file.error().message);
    return std::move(file.error());
  }
  m_file = std::move(*file);
  m_listener.made(m_capture, m_file->path());
  if (isCancelled()) {
    return std::nullopt;
  }
  auto source = m_devices.openLogcat(m_serial);
  if (!source) {
    if (!isCancelled()) {
      IV_LOG_WARNING("cannot open logcat on device {}: {}", m_serial,
                     source.error().message);
    }
    return isCancelled() ? std::nullopt
                         : std::optional(std::move(source.error()));
  }
  {
    const std::lock_guard lock(m_mutex);
    if (m_cancelled) {
      return std::nullopt;
    }
    m_source = source->get();
  }
  // Stops cancel from reaching the source before it is destroyed, however this
  // ends.
  const std::unique_ptr<IngestThread, void (*)(IngestThread*)> following(
      this, [](IngestThread* const i_thread) {
        const std::lock_guard lock(i_thread->m_mutex);
        i_thread->m_source = nullptr;
      });
  m_listener.started(m_capture);
  return follow(**source);
}

std::optional<base::Error> IngestThread::follow(ports::LiveSource& o_source) {
  LineAssembler assembler;
  std::vector<std::byte> buffer(READ_SIZE);
  auto next = std::chrono::steady_clock::now();  // when to write again
  while (true) {
    const auto left = std::chrono::ceil<std::chrono::milliseconds>(
        next - std::chrono::steady_clock::now());
    const auto result = o_source.read(
        buffer, assembler.lines().empty()
                    ? IDLE_WAIT
                    : std::max(left, std::chrono::milliseconds::zero()));
    if (result && result->state == base::READ_STATE_DATA) {
      assembler.add(std::span<const std::byte>(buffer).first(result->size));
    }
    const bool ended = !result || result->state == base::READ_STATE_END;

    const auto now = std::chrono::steady_clock::now();
    if (!assembler.lines().empty() &&
        (ended || now >= next || assembler.lines().size() >= PUBLISH_SIZE)) {
      if (auto written = write(assembler.lines()); !written) {
        return std::move(written.error());
      }
      assembler.takeLines();
      next = now + PUBLISH_EVERY;
    }
    if (!ended) {
      continue;
    }

    if (auto written = write(assembler.unfinished()); !written) {
      return std::move(written.error());
    }
    if (isCancelled()) {
      return std::nullopt;
    }
    if (result) {
      IV_LOG_WARNING("device {} log ended, capture {}", m_serial, m_capture);
      return base::Error{base::ERROR_CODE_IO, "the device's log ended"};
    }
    IV_LOG_WARNING("device {} read failed, capture {}: {}", m_serial, m_capture,
                   result.error().message);
    return result.error();
  }
}

std::expected<void, base::Error> IngestThread::write(
    const std::span<const std::byte> i_bytes) {
  if (i_bytes.empty()) {
    return {};
  }
  if (auto appended = m_file->append(i_bytes); !appended) {
    return appended;
  }
  m_size += i_bytes.size();
  m_listener.grew(m_capture, {m_size, false});
  return {};
}

bool IngestThread::isCancelled() {
  const std::lock_guard lock(m_mutex);
  return m_cancelled;
}

}  // namespace iv::logcat
