#include "IngestThread.h"

#include <algorithm>
#include <chrono>
#include <exception>
#include <ranges>
#include <utility>
#include <vector>

#include "iv/base/Log.h"
#include "iv/base/PathText.h"
#include "iv/base/ReadResult.h"
#include "iv/logcat/capture/JoinFinder.h"

namespace iv::logcat {
namespace {

constexpr size_t READ_SIZE = size_t{64} << 10U;
constexpr std::chrono::milliseconds PUBLISH_EVERY{100};
// With this much waiting, it is written without waiting for the time.
constexpr size_t PUBLISH_SIZE = size_t{1} << 20U;
// How long a read waits when there is nothing left to write.
constexpr std::chrono::milliseconds IDLE_WAIT{1000};
// How long a join waits for its first line to show in the other capture, which
// is written every 100 ms, and how often it looks.
constexpr std::chrono::seconds JOIN_PATIENCE{2};
constexpr std::chrono::milliseconds JOIN_RETRY{50};
// How much of the other capture is read at once.
constexpr uint64_t COPY_PIECE = uint64_t{1} << 20U;

// i_length bytes of a file from i_offset, or fewer at its end.
std::expected<std::vector<std::byte>, base::Error> readAt(
    ports::ByteSource& o_source, const uint64_t i_offset,
    const uint64_t i_length) {
  std::vector<std::byte> bytes(static_cast<size_t>(i_length));
  size_t filled = 0U;
  while (filled < bytes.size()) {
    const auto count =
        o_source.read(i_offset + filled, std::span(bytes).subspan(filled));
    if (!count) {
      return std::unexpected(count.error());
    }
    if (*count == 0U) {
      break;
    }
    filled += *count;
  }
  bytes.resize(filled);
  return bytes;
}

}  // namespace

IngestThread::IngestThread(const uint64_t i_capture, std::string i_serial,
                           std::optional<ports::FileRef> i_join,
                           ports::DeviceService& i_devices,
                           ports::TempFileStore& i_store,
                           IngestListener& i_listener)
    : m_capture(i_capture),
      m_serial(std::move(i_serial)),
      m_join(std::move(i_join)),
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
    return joinAlone();
  }
  auto source = m_devices.openLogcat(m_serial);
  if (!source) {
    if (!isCancelled()) {
      IV_LOG_WARNING("cannot open logcat on device {}: {}", m_serial,
                     source.error().message);
    }
    if (auto failed = joinAlone()) {
      return failed;
    }
    return isCancelled() ? std::nullopt
                         : std::optional(std::move(source.error()));
  }
  {
    const std::lock_guard lock(m_mutex);
    if (m_cancelled) {
      return joinAlone();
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
  LineAssembler assembler;
  if (m_join) {
    if (auto failed = join(**source, *m_join, assembler)) {
      return failed;
    }
  }
  return follow(**source, std::move(assembler));
}

std::optional<base::Error> IngestThread::join(ports::LiveSource& o_source,
                                              const ports::FileRef& i_from,
                                              LineAssembler& o_held) {
  IV_LOG_INFO("capture {} joins {}", m_capture,
              base::PathText::utf8(i_from.path));
  std::vector<std::byte> buffer(READ_SIZE);
  // Reads the device for at most i_wait, and says whether its log has ended,
  // which a stop also does.
  const auto readFor = [&](const std::chrono::milliseconds i_wait) {
    const auto result = o_source.read(buffer, i_wait);
    if (!result || result->state == base::READ_STATE_END) {
      return true;
    }
    if (result->state == base::READ_STATE_DATA) {
      o_held.add(std::span<const std::byte>(buffer).first(result->size));
    }
    return false;
  };

  // The first line, as long as the device takes to give one: logcat gives its
  // newest at once.
  bool ended = false;
  while (JoinFinder::firstLine(o_held.lines()).empty() && !ended) {
    ended = readFor(IDLE_WAIT);
  }
  const std::span<const std::byte> found =
      JoinFinder::firstLine(o_held.lines());
  const std::vector<std::byte> first(found.begin(), found.end());

  // Then where it is in the other capture, which may not have it yet.
  std::optional<uint64_t> at;
  if (!first.empty()) {
    const auto deadline = std::chrono::steady_clock::now() + JOIN_PATIENCE;
    uint64_t seen = 0U;
    while (true) {
      at = lookFor(i_from, first, seen);
      const auto now = std::chrono::steady_clock::now();
      if (at || ended || now >= deadline) {
        break;
      }
      // The device is read meanwhile, so that it does not wait for this.
      const auto next = now + JOIN_RETRY;
      while (!ended && std::chrono::steady_clock::now() < next) {
        ended = readFor(std::chrono::ceil<std::chrono::milliseconds>(
            next - std::chrono::steady_clock::now()));
      }
    }
  }

  // No first line: the stream ended before it gave one, so nothing follows
  // the copy, and nothing can be missing.
  const auto copied = copy(i_from, first.empty() ? std::nullopt : at);
  if (!copied) {
    return std::move(copied.error());
  }
  const JoinState state =
      *copied && (first.empty() || at) ? JOIN_STATE_JOINED : JOIN_STATE_GAP;
  if (state == JOIN_STATE_GAP) {
    IV_LOG_WARNING(
        "capture {}: its first line is not in {}, lines may be "
        "missing",
        m_capture, base::PathText::utf8(i_from.path));
  }

  // What is held, from the first line on: the dividers before it are already
  // in the other capture.
  const std::span<const std::byte> lines = o_held.lines();
  const std::span<const std::byte> from = JoinFinder::firstLine(lines);
  if (!from.empty()) {
    if (auto written = write(
            lines.subspan(static_cast<size_t>(from.data() - lines.data())));
        !written) {
      return std::move(written.error());
    }
  }
  o_held.takeLines();
  m_listener.joined(m_capture, state);
  return std::nullopt;
}

std::optional<base::Error> IngestThread::joinAlone() {
  if (!m_join) {
    return std::nullopt;
  }
  // Nothing follows the copy, so nothing can be missing.
  const auto copied = copy(*m_join, std::nullopt);
  if (!copied) {
    return std::move(copied.error());
  }
  m_listener.joined(m_capture, *copied ? JOIN_STATE_JOINED : JOIN_STATE_GAP);
  return std::nullopt;
}

std::optional<uint64_t> IngestThread::lookFor(
    const ports::FileRef& i_from, const std::span<const std::byte> i_line,
    uint64_t& o_seen) {
  if (i_line.size() >= COPY_PIECE) {
    return std::nullopt;  // no log has such lines
  }
  auto source = m_store.open(i_from);
  if (!source) {
    IV_LOG_DEBUG("cannot read {}: {}", base::PathText::utf8(i_from.path),
                 source.error().message);
    return std::nullopt;
  }
  const uint64_t size = (*source)->size();
  if (size < o_seen + 1U && o_seen > 0U) {
    return std::nullopt;  // nothing new
  }
  const uint64_t length = i_line.size();
  // One byte more before a piece, to see whether a line starts at its start.
  const auto lookIn = [&](const uint64_t i_start,
                          const uint64_t i_to) -> std::optional<uint64_t> {
    const uint64_t begin = i_start > 0U ? i_start - 1U : 0U;
    const auto piece = readAt(**source, begin, i_to - begin);
    if (!piece) {
      return std::nullopt;
    }
    return JoinFinder::lastAt(i_line, *piece, begin);
  };
  std::optional<uint64_t> at;
  if (o_seen == 0U) {
    // At first from the end, piece by piece: the line is most likely there.
    // Each piece reaches into the one after it, for a line across the two.
    uint64_t end = size;
    while (!at && end > 0U) {
      const uint64_t start = end > COPY_PIECE ? end - COPY_PIECE : 0U;
      at = lookIn(start, end);
      // A piece is longer than a line, so this goes back each time.
      end = start > 0U ? start + length : 0U;
    }
  } else {
    // After that, only what came since, and the end of what was seen.
    at = lookIn(o_seen > length ? o_seen - length : 0U, size);
  }
  o_seen = size;
  return at;
}

std::expected<bool, base::Error> IngestThread::copy(
    const ports::FileRef& i_from, std::optional<uint64_t> i_end) {
  auto source = m_store.open(i_from);
  if (!source) {
    IV_LOG_WARNING("cannot read {} to join it: {}",
                   base::PathText::utf8(i_from.path), source.error().message);
    return false;
  }
  uint64_t end = i_end.value_or((*source)->size());
  if (!i_end) {
    // Its whole lines: a line still on its way is left to the other window.
    while (end > 0U) {
      const uint64_t start = end > COPY_PIECE ? end - COPY_PIECE : 0U;
      const auto piece = readAt(**source, start, end - start);
      if (!piece) {
        return false;
      }
      const auto last =
          std::ranges::find(std::views::reverse(*piece), std::byte{'\n'});
      if (last != std::views::reverse(*piece).end()) {
        end = start + static_cast<uint64_t>(piece->rend() - last);
        break;
      }
      end = start;
    }
  }
  // Whole even after a stop: the copy is the log the user asked for.
  for (uint64_t offset = 0U; offset < end;) {
    const auto piece =
        readAt(**source, offset, std::min(COPY_PIECE, end - offset));
    if (!piece || piece->empty()) {
      return false;
    }
    if (auto written = write(*piece); !written) {
      return std::unexpected(std::move(written.error()));
    }
    offset += piece->size();
  }
  return true;
}

std::optional<base::Error> IngestThread::follow(ports::LiveSource& o_source,
                                                LineAssembler i_assembler) {
  LineAssembler assembler = std::move(i_assembler);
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
