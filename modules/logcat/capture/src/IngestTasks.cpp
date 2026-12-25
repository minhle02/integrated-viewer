#include "IngestTasks.h"

#include <exception>
#include <expected>
#include <utility>

#include "JoinCopy.h"
#include "iv/base/Log.h"

namespace iv::logcat {
namespace {

base::Error failureOf(const std::exception& i_failure) {
  return base::Error{base::ERROR_CODE_UNKNOWN, i_failure.what()};
}

}  // namespace

IngestMakeTask::IngestMakeTask(io::Reply<IngestMsg> i_reply,
                               const uint32_t i_capture,
                               ports::TempFileStore& o_store)
    : m_reply(std::move(i_reply)), m_capture(i_capture), m_store(o_store) {}

void IngestMakeTask::run() noexcept {
  try {
    std::expected<std::unique_ptr<ports::TempFile>, base::Error> file =
        std::unexpected(base::Error{base::ERROR_CODE_UNKNOWN, ""});
    try {
      file = m_store.create();
    } catch (const std::exception& failure) {
      file = std::unexpected(failureOf(failure));
    }
    if (!file) {
      IV_LOG_ERROR("cannot make a file, capture {}: {}", m_capture,
                   file.error().message);
    }
    m_reply.post(IngestFileMade{m_capture, std::move(file)});
  } catch (...) {
    std::terminate();
  }
}

IngestWriteTask::IngestWriteTask(io::Reply<IngestMsg> i_reply,
                                 const uint32_t i_capture,
                                 std::unique_ptr<ports::TempFile> i_file,
                                 std::vector<std::byte> i_bytes)
    : m_reply(std::move(i_reply)),
      m_capture(i_capture),
      m_file(std::move(i_file)),
      m_bytes(std::move(i_bytes)) {}

void IngestWriteTask::run() noexcept {
  try {
    std::optional<base::Error> error;
    try {
      if (auto appended = m_file->append(m_bytes); !appended) {
        error = std::move(appended.error());
      }
    } catch (const std::exception& failure) {
      error = failureOf(failure);
    }
    const uint64_t count = error ? 0U : m_bytes.size();
    m_reply.post(
        IngestWritten{m_capture, std::move(m_file), count, std::move(error)});
  } catch (...) {
    std::terminate();
  }
}

IngestLookTask::IngestLookTask(io::Reply<IngestMsg> i_reply,
                               const uint32_t i_capture,
                               ports::TempFileStore& o_store,
                               ports::FileRef i_from,
                               std::vector<std::byte> i_line,
                               const uint64_t i_seen)
    : m_reply(std::move(i_reply)),
      m_capture(i_capture),
      m_store(o_store),
      m_from(std::move(i_from)),
      m_line(std::move(i_line)),
      m_seen(i_seen) {}

void IngestLookTask::run() noexcept {
  try {
    std::optional<uint64_t> at;
    uint64_t seen = m_seen;
    try {
      at = JoinCopy::lookFor(m_store, m_from, m_line, seen);
    } catch (const std::exception& failure) {
      IV_LOG_WARNING("cannot look in the joined capture: {}", failure.what());
    }
    m_reply.post(IngestLooked{m_capture, at, seen});
  } catch (...) {
    std::terminate();
  }
}

IngestCopyTask::IngestCopyTask(io::Reply<IngestMsg> i_reply,
                               const uint32_t i_capture,
                               std::unique_ptr<ports::TempFile> i_file,
                               ports::TempFileStore& o_store,
                               ports::FileRef i_from,
                               const std::optional<uint64_t> i_end)
    : m_reply(std::move(i_reply)),
      m_capture(i_capture),
      m_file(std::move(i_file)),
      m_store(o_store),
      m_from(std::move(i_from)),
      m_end(i_end) {}

void IngestCopyTask::run() noexcept {
  try {
    uint64_t written = 0U;
    std::expected<bool, base::Error> copied = false;
    try {
      copied = JoinCopy::copy(m_store, m_from, m_end, *m_file, written);
    } catch (const std::exception& failure) {
      copied = std::unexpected(failureOf(failure));
    }
    m_reply.post(
        IngestCopied{m_capture, std::move(m_file), written, std::move(copied)});
  } catch (...) {
    std::terminate();
  }
}

IngestReleaseTask::IngestReleaseTask(io::Reply<IngestMsg> i_reply,
                                     const uint32_t i_capture,
                                     std::unique_ptr<ports::TempFile> i_file)
    : m_reply(std::move(i_reply)),
      m_capture(i_capture),
      m_file(std::move(i_file)) {}

void IngestReleaseTask::run() noexcept {
  try {
    m_file.reset();
    m_reply.post(IngestReleased{m_capture});
  } catch (...) {
    std::terminate();
  }
}

}  // namespace iv::logcat
