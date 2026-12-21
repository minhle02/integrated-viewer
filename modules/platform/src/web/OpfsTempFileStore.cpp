#include "iv/platform/OpfsTempFileStore.h"

#include <emscripten/em_macros.h>
#include <emscripten/eventloop.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <utility>
#include <vector>

#include "BrowserCall.h"
#include "OpfsCalls.h"
#include "iv/platform/TempFileName.h"

namespace iv::platform {
namespace {

// A file of the folder, as listed.
struct Listed {
  std::string name;
  double writtenMs = 0.0;  // when it was last written, in ms since 1970
  double sizeBytes = 0.0;
};

}  // namespace
}  // namespace iv::platform

extern "C" {

EMSCRIPTEN_KEEPALIVE void ivWebOpfsListed(void* const o_list,
                                          const char* const i_name,
                                          const double i_writtenMs,
                                          const double i_sizeBytes) {
  static_cast<std::vector<iv::platform::Listed>*>(o_list)->push_back(
      {i_name, i_writtenMs, i_sizeBytes});
}

}  // extern "C"

namespace iv::platform {
namespace {

// How many names are tried before giving up.
constexpr uint32_t NAME_TRIES = 100U;
constexpr double CREATE_ANSWER_TAKEN = -1.0;
// What ivWebOpfsRemove answers besides 0, which is removed.
constexpr double OPFS_REMOVE_HELD = 1.0;
constexpr double OPFS_REMOVE_ABSENT = 2.0;
// What ivWebOpfsIsWritten answers.
constexpr double OPFS_WRITTEN = 1.0;
constexpr double OPFS_WRITTEN_NO_FILE = -1.0;

// An open file of the store, which is deleted again if left empty.
class OpfsTempFile final : public ports::TempFile {
 public:
  OpfsTempFile(std::string i_folder, std::string i_name,
               emscripten::ProxyingQueue& o_queue, const pthread_t i_thread)
      : m_folder(std::move(i_folder)),
        m_name(std::move(i_name)),
        m_path(std::filesystem::path(m_folder) / m_name),
        m_queue(o_queue),
        m_thread(i_thread) {}
  OpfsTempFile(const OpfsTempFile&) = delete;
  OpfsTempFile& operator=(const OpfsTempFile&) = delete;
  ~OpfsTempFile() override {
    // There is no one to tell if it fails: an empty file is then left.
    [[maybe_unused]] const auto closed = BrowserCall::make(
        m_queue, m_thread, [this](const BrowserCall::Answer& i_answer) {
          ivWebOpfsClose(m_folder.c_str(), m_name.c_str(), m_isEmpty ? 1 : 0,
                         i_answer.context, i_answer.value, i_answer.error);
        });
  }

  const std::filesystem::path& path() const override { return m_path; }

  std::expected<void, base::Error> append(
      const std::span<const std::byte> i_bytes) override {
    if (i_bytes.empty()) {
      return {};
    }
    // Whatever part gets written is kept.
    m_isEmpty = false;
    const auto written = BrowserCall::make(
        m_queue, m_thread,
        [this, i_bytes](const BrowserCall::Answer& i_answer) {
          ivWebOpfsAppend(m_folder.c_str(), m_name.c_str(), i_bytes.data(),
                          static_cast<uint32_t>(i_bytes.size()),
                          i_answer.context, i_answer.value, i_answer.error);
        });
    if (!written) {
      return std::unexpected(
          base::Error{base::ERROR_CODE_IO,
                      std::format("cannot write {}: {}", m_path.string(),
                                  written.error().message)});
    }
    return {};
  }

 private:
  std::string m_folder;
  std::string m_name;
  std::filesystem::path m_path;
  emscripten::ProxyingQueue& m_queue;
  pthread_t m_thread;
  bool m_isEmpty = true;
};

}  // namespace

OpfsTempFileStore::OpfsTempFileStore(std::string i_folder, std::string i_prefix)
    : m_folder(std::move(i_folder)), m_prefix(std::move(i_prefix)) {
  // The thread goes back to its event loop and stays there, where the calls and
  // the browser's answers reach it.
  m_thread = std::jthread([] { emscripten_runtime_keepalive_push(); });
}

OpfsTempFileStore::~OpfsTempFileStore() {
  // With nothing to keep it, the thread ends.
  m_queue.proxyAsync(m_thread.native_handle(),
                     [] { emscripten_runtime_keepalive_pop(); });
}

std::expected<std::unique_ptr<ports::ByteSource>, base::Error>
OpfsTempFileStore::open(const ports::FileRef& i_file) {
  const std::filesystem::path& path = i_file.path;
  const std::string name = path.filename().string();
  if (path.parent_path() != std::filesystem::path(m_folder) || name.empty()) {
    return std::unexpected(base::Error{base::ERROR_CODE_NOT_FOUND,
                                       "not a file: " + path.string()});
  }
  const auto size = BrowserCall::make(
      m_queue, m_thread.native_handle(),
      [this, &name](const BrowserCall::Answer& i_answer) {
        ivWebOpfsSize(m_folder.c_str(), name.c_str(), i_answer.context,
                      i_answer.value, i_answer.error);
      });
  if (!size) {
    return std::unexpected(size.error());
  }
  if (*size == OPFS_SIZE_NO_FILE) {
    return std::unexpected(base::Error{base::ERROR_CODE_NOT_FOUND,
                                       "not a file: " + path.string()});
  }
  return std::make_unique<OpfsByteSource>(m_folder, name,
                                          static_cast<uint64_t>(*size), m_queue,
                                          m_thread.native_handle());
}

std::expected<std::unique_ptr<ports::TempFile>, base::Error>
OpfsTempFileStore::create() {
  int64_t time = std::chrono::duration_cast<std::chrono::nanoseconds>(
                     std::chrono::system_clock::now().time_since_epoch())
                     .count();
  std::string name;
  for (uint32_t attempt = 0U; attempt < NAME_TRIES; ++attempt, ++time) {
    name = TempFileName::make(m_prefix, time);
    const auto made = BrowserCall::make(
        m_queue, m_thread.native_handle(),
        [this, &name](const BrowserCall::Answer& i_answer) {
          ivWebOpfsCreate(m_folder.c_str(), name.c_str(), i_answer.context,
                          i_answer.value, i_answer.error);
        });
    if (!made) {
      return std::unexpected(base::Error{
          base::ERROR_CODE_IO, std::format("cannot make {}/{}: {}", m_folder,
                                           name, made.error().message)});
    }
    if (*made != CREATE_ANSWER_TAKEN) {
      return std::make_unique<OpfsTempFile>(m_folder, std::move(name), m_queue,
                                            m_thread.native_handle());
    }
  }
  return std::unexpected(base::Error{
      base::ERROR_CODE_IO,
      std::format("cannot make {}/{}: it is there already", m_folder, name)});
}

std::expected<std::vector<ports::StoredFile>, base::Error>
OpfsTempFileStore::list() {
  std::vector<Listed> files;
  const auto listed = BrowserCall::make(
      m_queue, m_thread.native_handle(),
      [this, &files](const BrowserCall::Answer& i_answer) {
        ivWebOpfsList(m_folder.c_str(), &files, i_answer.context,
                      i_answer.value, i_answer.error);
      });
  if (!listed) {
    return std::unexpected(listed.error());
  }
  std::vector<ports::StoredFile> own;
  for (const Listed& file : files) {
    if (!TempFileName::isOwn(m_prefix, file.name)) {
      continue;
    }
    own.push_back(
        {file.name, static_cast<uint64_t>(file.sizeBytes),
         std::chrono::system_clock::time_point(
             std::chrono::milliseconds(static_cast<int64_t>(file.writtenMs)))});
  }
  return own;
}

std::expected<ports::RemoveOutcome, base::Error> OpfsTempFileStore::remove(
    const std::filesystem::path& i_path) {
  const std::string name = i_path.filename().string();
  if (i_path.parent_path() != std::filesystem::path(m_folder) ||
      !TempFileName::isOwn(m_prefix, name)) {
    return std::unexpected(
        base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                    "not a file of this store: " + i_path.string()});
  }
  const auto answer = BrowserCall::make(
      m_queue, m_thread.native_handle(),
      [this, &name](const BrowserCall::Answer& i_answer) {
        ivWebOpfsRemove(m_folder.c_str(), name.c_str(), i_answer.context,
                        i_answer.value, i_answer.error);
      });
  if (!answer) {
    return std::unexpected(answer.error());
  }
  if (*answer == OPFS_REMOVE_HELD) {
    return ports::REMOVE_OUTCOME_IN_USE;
  }
  return *answer == OPFS_REMOVE_ABSENT ? ports::REMOVE_OUTCOME_GONE
                                       : ports::REMOVE_OUTCOME_REMOVED;
}

std::expected<bool, base::Error> OpfsTempFileStore::isWritten(
    const ports::FileRef& i_file) {
  const std::filesystem::path& path = i_file.path;
  const std::string name = path.filename().string();
  if (path.parent_path() != std::filesystem::path(m_folder) || name.empty()) {
    return std::unexpected(base::Error{base::ERROR_CODE_NOT_FOUND,
                                       "not a file: " + path.string()});
  }
  const auto answer = BrowserCall::make(
      m_queue, m_thread.native_handle(),
      [this, &name](const BrowserCall::Answer& i_answer) {
        ivWebOpfsIsWritten(m_folder.c_str(), name.c_str(), i_answer.context,
                           i_answer.value, i_answer.error);
      });
  if (!answer) {
    return std::unexpected(answer.error());
  }
  if (*answer == OPFS_WRITTEN_NO_FILE) {
    return std::unexpected(base::Error{base::ERROR_CODE_NOT_FOUND,
                                       "not a file: " + path.string()});
  }
  return *answer == OPFS_WRITTEN;
}

std::expected<void, base::Error> OpfsTempFileStore::removeOlderThan(
    const std::chrono::system_clock::time_point i_limit) {
  std::vector<Listed> files;
  const auto listed = BrowserCall::make(
      m_queue, m_thread.native_handle(),
      [this, &files](const BrowserCall::Answer& i_answer) {
        ivWebOpfsList(m_folder.c_str(), &files, i_answer.context,
                      i_answer.value, i_answer.error);
      });
  if (!listed) {
    return std::unexpected(listed.error());
  }
  const auto limitMs =
      static_cast<double>(std::chrono::duration_cast<std::chrono::milliseconds>(
                              i_limit.time_since_epoch())
                              .count());
  std::expected<void, base::Error> result;
  for (const Listed& file : files) {
    if (!TempFileName::isOwn(m_prefix, file.name) ||
        file.writtenMs >= limitMs) {
      continue;
    }
    const auto removed = BrowserCall::make(
        m_queue, m_thread.native_handle(),
        [this, &file](const BrowserCall::Answer& i_answer) {
          ivWebOpfsRemove(m_folder.c_str(), file.name.c_str(), i_answer.context,
                          i_answer.value, i_answer.error);
        });
    if (!removed) {
      // The others are still tried.
      result = std::unexpected(removed.error());
    }
  }
  return result;
}

}  // namespace iv::platform
