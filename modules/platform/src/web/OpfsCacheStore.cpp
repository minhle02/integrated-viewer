#include "iv/platform/OpfsCacheStore.h"

#include <emscripten/eventloop.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <utility>

#include "BrowserCall.h"
#include "OpfsCalls.h"
#include "iv/base/Log.h"

namespace iv::platform {
namespace {

constexpr std::string_view LOCK_NAME = "writer.lock";
constexpr std::array<const char*, ports::CACHE_FILE_MAX> FILE_NAMES = {
    "journal", "blocks.pack"};
constexpr double LOCK_ANSWER_HELD = -1.0;
// The depths ivWebOpfsRemoveCaches takes.
constexpr int32_t REMOVE_IN_CACHES = 1;
constexpr int32_t REMOVE_IN_SOURCES = 2;

class OpfsWriterLock final : public ports::WriterLock {
 public:
  OpfsWriterLock(const double i_number, emscripten::ProxyingQueue& o_queue,
                 const pthread_t i_thread)
      : m_number(i_number), m_queue(o_queue), m_thread(i_thread) {}
  OpfsWriterLock(const OpfsWriterLock&) = delete;
  OpfsWriterLock& operator=(const OpfsWriterLock&) = delete;
  ~OpfsWriterLock() override {
    // There is no one to tell if it fails: the lock then ends with the tab.
    [[maybe_unused]] const auto released = BrowserCall::make(
        m_queue, m_thread, [this](const BrowserCall::Answer& i_answer) {
          ivWebOpfsUnlock(m_number, i_answer.context, i_answer.value,
                          i_answer.error);
        });
  }

 private:
  double m_number;
  emscripten::ProxyingQueue& m_queue;
  pthread_t m_thread;
};

// No bytes: a cache file not written yet.
class EmptySource final : public ports::ByteSource {
 public:
  uint64_t size() const override { return 0U; }
  std::expected<size_t, base::Error> read(const uint64_t,
                                          const std::span<std::byte>) override {
    return 0U;
  }
};

class OpfsAppendFile final : public ports::AppendFile {
 public:
  OpfsAppendFile(std::string i_folder, std::string i_name,
                 const uint64_t i_size, emscripten::ProxyingQueue& o_queue,
                 const pthread_t i_thread)
      : m_folder(std::move(i_folder)),
        m_name(std::move(i_name)),
        m_size(i_size),
        m_queue(o_queue),
        m_thread(i_thread) {}
  OpfsAppendFile(const OpfsAppendFile&) = delete;
  OpfsAppendFile& operator=(const OpfsAppendFile&) = delete;
  ~OpfsAppendFile() override {
    [[maybe_unused]] const auto closed = BrowserCall::make(
        m_queue, m_thread, [this](const BrowserCall::Answer& i_answer) {
          ivWebOpfsClose(m_folder.c_str(), m_name.c_str(), 0, i_answer.context,
                         i_answer.value, i_answer.error);
        });
  }

  uint64_t size() const override { return m_size; }

  std::expected<void, base::Error> append(
      const std::span<const std::byte> i_bytes) override {
    if (i_bytes.empty()) {
      return {};
    }
    const auto written = BrowserCall::make(
        m_queue, m_thread,
        [this, i_bytes](const BrowserCall::Answer& i_answer) {
          ivWebOpfsAppend(m_folder.c_str(), m_name.c_str(), i_bytes.data(),
                          static_cast<uint32_t>(i_bytes.size()),
                          i_answer.context, i_answer.value, i_answer.error);
        });
    if (!written) {
      return std::unexpected(base::Error{
          base::ERROR_CODE_IO, std::format("cannot write {}/{}: {}", m_folder,
                                           m_name, written.error().message)});
    }
    m_size += i_bytes.size();
    return {};
  }

 private:
  std::string m_folder;
  std::string m_name;
  uint64_t m_size;
  emscripten::ProxyingQueue& m_queue;
  pthread_t m_thread;
};

class OpfsCacheFolder final : public ports::CacheFolder {
 public:
  OpfsCacheFolder(std::string i_folder, emscripten::ProxyingQueue& o_queue,
                  const pthread_t i_thread)
      : m_folder(std::move(i_folder)), m_queue(o_queue), m_thread(i_thread) {}

  std::unique_ptr<ports::WriterLock> tryLock() override {
    const auto number = BrowserCall::make(
        m_queue, m_thread, [this](const BrowserCall::Answer& i_answer) {
          ivWebOpfsLock(m_folder.c_str(), LOCK_NAME.data(), i_answer.context,
                        i_answer.value, i_answer.error);
        });
    if (!number || *number == LOCK_ANSWER_HELD) {
      return nullptr;
    }
    return std::make_unique<OpfsWriterLock>(*number, m_queue, m_thread);
  }

  std::expected<std::unique_ptr<ports::ByteSource>, base::Error> read(
      const ports::CacheFile i_file) override {
    const char* const name = FILE_NAMES.at(i_file);
    const auto size = BrowserCall::make(
        m_queue, m_thread, [this, name](const BrowserCall::Answer& i_answer) {
          ivWebOpfsSize(m_folder.c_str(), name, i_answer.context,
                        i_answer.value, i_answer.error);
        });
    if (!size) {
      return std::unexpected(size.error());
    }
    if (*size == OPFS_SIZE_NO_FILE) {
      return std::make_unique<EmptySource>();
    }
    return std::make_unique<OpfsByteSource>(
        m_folder, name, static_cast<uint64_t>(*size), m_queue, m_thread);
  }

  std::expected<std::unique_ptr<ports::AppendFile>, base::Error> append(
      const ports::CacheFile i_file, const uint64_t i_keepBytes) override {
    const char* const name = FILE_NAMES.at(i_file);
    const auto size = BrowserCall::make(
        m_queue, m_thread,
        [this, name, i_keepBytes](const BrowserCall::Answer& i_answer) {
          ivWebOpfsOpenAppend(m_folder.c_str(), name,
                              static_cast<double>(i_keepBytes),
                              i_answer.context, i_answer.value, i_answer.error);
        });
    if (!size) {
      return std::unexpected(size.error());
    }
    return std::make_unique<OpfsAppendFile>(
        m_folder, name, static_cast<uint64_t>(*size), m_queue, m_thread);
  }

 private:
  std::string m_folder;
  emscripten::ProxyingQueue& m_queue;
  pthread_t m_thread;
};

}  // namespace

OpfsCacheStore::OpfsCacheStore(std::string i_root) : m_root(std::move(i_root)) {
  // The thread goes back to its event loop and stays there, where the calls and
  // the browser's answers reach it.
  m_thread = std::jthread([] { emscripten_runtime_keepalive_push(); });
}

OpfsCacheStore::~OpfsCacheStore() {
  // With nothing to keep it, the thread ends.
  m_queue.proxyAsync(m_thread.native_handle(),
                     [] { emscripten_runtime_keepalive_pop(); });
}

std::string OpfsCacheStore::folderOf(
    const std::filesystem::path& i_source) const {
  return std::format("{}/{}", m_root, i_source.filename().string());
}

std::unique_ptr<ports::CacheFolder> OpfsCacheStore::open(
    const std::filesystem::path& i_source, const std::string_view i_identity) {
  const std::string path = std::format("{}/{}", folderOf(i_source), i_identity);
  // Whether it can be written at all: its lock file can be made, and held or
  // found held.
  const auto number = BrowserCall::make(
      m_queue, m_thread.native_handle(),
      [&path](const BrowserCall::Answer& i_answer) {
        ivWebOpfsLock(path.c_str(), LOCK_NAME.data(), i_answer.context,
                      i_answer.value, i_answer.error);
      });
  if (!number) {
    IV_LOG_INFO("no cache for {}: {}", i_source.string(),
                number.error().message);
    return nullptr;
  }
  if (*number != LOCK_ANSWER_HELD) {
    OpfsWriterLock let(*number, m_queue, m_thread.native_handle());
  }
  return std::make_unique<OpfsCacheFolder>(path, m_queue,
                                           m_thread.native_handle());
}

void OpfsCacheStore::removeOthers(const std::filesystem::path& i_source,
                                  const std::string_view i_identity) {
  const std::string folder = folderOf(i_source);
  const std::string keep(i_identity);
  const auto removed = BrowserCall::make(
      m_queue, m_thread.native_handle(),
      [&folder, &keep](const BrowserCall::Answer& i_answer) {
        ivWebOpfsRemoveCaches(folder.c_str(), keep.c_str(), REMOVE_IN_CACHES,
                              i_answer.context, i_answer.value, i_answer.error);
      });
  if (!removed) {
    IV_LOG_WARNING("cannot remove old caches: {}", removed.error().message);
  }
}

void OpfsCacheStore::removeAll() {
  const auto removed = BrowserCall::make(
      m_queue, m_thread.native_handle(),
      [this](const BrowserCall::Answer& i_answer) {
        ivWebOpfsRemoveCaches(m_root.c_str(), "", REMOVE_IN_SOURCES,
                              i_answer.context, i_answer.value, i_answer.error);
      });
  if (!removed) {
    IV_LOG_WARNING("cannot remove the caches: {}", removed.error().message);
  }
}

}  // namespace iv::platform
