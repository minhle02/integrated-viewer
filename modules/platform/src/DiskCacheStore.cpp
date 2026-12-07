#include "iv/platform/DiskCacheStore.h"

#include <array>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <format>
#include <string>
#include <system_error>
#include <utility>

#include "iv/base/Log.h"
#include "iv/platform/StdFileSystem.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace iv::platform {
namespace {

constexpr std::string_view CACHES_FOLDER = ".iv_cache";
constexpr std::string_view LOCK_NAME = "writer.lock";
constexpr std::array<std::string_view, ports::CACHE_FILE_MAX> FILE_NAMES = {
    "journal", "blocks.pack"};

base::Error ioError(const std::string& i_what, const std::error_code& i_why) {
  return {base::ERROR_CODE_IO, std::format("{}: {}", i_what, i_why.message())};
}

#if defined(_WIN32)
// A handle opened with no sharing: no other can open the file while it lives.
class DiskWriterLock final : public ports::WriterLock {
 public:
  explicit DiskWriterLock(const HANDLE i_handle) : m_handle(i_handle) {}
  DiskWriterLock(const DiskWriterLock&) = delete;
  DiskWriterLock& operator=(const DiskWriterLock&) = delete;
  ~DiskWriterLock() override { ::CloseHandle(m_handle); }

 private:
  HANDLE m_handle;
};

std::unique_ptr<ports::WriterLock> lockAt(const std::filesystem::path& i_path) {
  const HANDLE handle =
      ::CreateFileW(i_path.c_str(), GENERIC_READ | GENERIC_WRITE, 0U, nullptr,
                    OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (handle == INVALID_HANDLE_VALUE) {
    return nullptr;
  }
  return std::make_unique<DiskWriterLock>(handle);
}
#else
// flock: held by the open file, so a second open in this process is refused
// too, and let go when the process ends.
class DiskWriterLock final : public ports::WriterLock {
 public:
  explicit DiskWriterLock(const int i_descriptor)
      : m_descriptor(i_descriptor) {}
  DiskWriterLock(const DiskWriterLock&) = delete;
  DiskWriterLock& operator=(const DiskWriterLock&) = delete;
  ~DiskWriterLock() override { ::close(m_descriptor); }

 private:
  int m_descriptor;
};

std::unique_ptr<ports::WriterLock> lockAt(const std::filesystem::path& i_path) {
  const int descriptor =
      ::open(i_path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
  if (descriptor < 0) {
    return nullptr;
  }
  if (::flock(descriptor, LOCK_EX | LOCK_NB) != 0) {
    ::close(descriptor);
    return nullptr;
  }
  return std::make_unique<DiskWriterLock>(descriptor);
}
#endif

// No bytes: a cache file not written yet.
class EmptySource final : public ports::ByteSource {
 public:
  uint64_t size() const override { return 0U; }
  std::expected<size_t, base::Error> read(const uint64_t,
                                          const std::span<std::byte>) override {
    return 0U;
  }
};

struct FileCloser {
  void operator()(std::FILE* const i_file) const { std::fclose(i_file); }
};
using FileHandle = std::unique_ptr<std::FILE, FileCloser>;

class DiskAppendFile final : public ports::AppendFile {
 public:
  DiskAppendFile(std::filesystem::path i_path, FileHandle i_file,
                 const uint64_t i_size)
      : m_path(std::move(i_path)), m_file(std::move(i_file)), m_size(i_size) {}

  uint64_t size() const override { return m_size; }

  std::expected<void, base::Error> append(
      const std::span<const std::byte> i_bytes) override {
    if (i_bytes.empty()) {
      return {};
    }
    // Flushed, so that a reader opened next sees the bytes.
    if (std::fwrite(i_bytes.data(), 1U, i_bytes.size(), m_file.get()) !=
            i_bytes.size() ||
        std::fflush(m_file.get()) != 0) {
      return std::unexpected(
          ioError("cannot write " + m_path.string(),
                  std::error_code(errno, std::generic_category())));
    }
    m_size += i_bytes.size();
    return {};
  }

 private:
  std::filesystem::path m_path;
  FileHandle m_file;
  uint64_t m_size;
};

class DiskCacheFolder final : public ports::CacheFolder {
 public:
  explicit DiskCacheFolder(std::filesystem::path i_folder)
      : m_folder(std::move(i_folder)) {}

  std::unique_ptr<ports::WriterLock> tryLock() override {
    return lockAt(m_folder / LOCK_NAME);
  }

  std::expected<std::unique_ptr<ports::ByteSource>, base::Error> read(
      const ports::CacheFile i_file) override {
    const std::filesystem::path path = pathOf(i_file);
    std::error_code status;
    if (!std::filesystem::exists(path, status)) {
      return std::make_unique<EmptySource>();
    }
    StdFileSystem files;
    return files.open(path);
  }

  std::expected<std::unique_ptr<ports::AppendFile>, base::Error> append(
      const ports::CacheFile i_file, const uint64_t i_keepBytes) override {
    const std::filesystem::path path = pathOf(i_file);
    std::error_code status;
    uint64_t size = 0U;
    if (std::filesystem::exists(path, status)) {
      size = std::filesystem::file_size(path, status);
      if (!status && size > i_keepBytes) {
        std::filesystem::resize_file(path, i_keepBytes, status);
        size = i_keepBytes;
      }
      if (status) {
        return std::unexpected(ioError("cannot cut " + path.string(), status));
      }
    }
    FileHandle file(std::fopen(path.string().c_str(), "ab"));
    if (!file) {
      return std::unexpected(
          ioError("cannot open " + path.string(),
                  std::error_code(errno, std::generic_category())));
    }
    return std::make_unique<DiskAppendFile>(path, std::move(file), size);
  }

 private:
  std::filesystem::path pathOf(const ports::CacheFile i_file) const {
    return m_folder / FILE_NAMES.at(i_file);
  }

  std::filesystem::path m_folder;
};

}  // namespace

std::filesystem::path DiskCacheStore::cachesOf(
    const std::filesystem::path& i_source) {
  return i_source.parent_path() / CACHES_FOLDER / i_source.filename();
}

std::unique_ptr<ports::CacheFolder> DiskCacheStore::open(
    const std::filesystem::path& i_source, const std::string_view i_identity) {
  const std::filesystem::path folder = cachesOf(i_source) / i_identity;
  std::error_code status;
  std::filesystem::create_directories(folder, status);
  if (status) {
    IV_LOG_INFO("no cache for {}: {}", i_source.string(), status.message());
    return nullptr;
  }
  // A folder that can be made but not written, such as on some shares.
  const FileHandle probe(
      std::fopen((folder / LOCK_NAME).string().c_str(), "ab"));
  if (!probe) {
    IV_LOG_INFO("no cache for {}: cannot write in {}", i_source.string(),
                folder.string());
    return nullptr;
  }
  return std::make_unique<DiskCacheFolder>(folder);
}

void DiskCacheStore::removeOthers(const std::filesystem::path& i_source,
                                  const std::string_view i_identity) {
  const std::filesystem::path caches = cachesOf(i_source);
  std::error_code status;
  std::filesystem::directory_iterator entry(caches, status);
  for (const std::filesystem::directory_iterator end; !status && entry != end;
       entry.increment(status)) {
    std::error_code failure;
    if (!entry->is_directory(failure) ||
        entry->path().filename() == i_identity) {
      continue;
    }
    // One in use is left, for a later open to remove. The lock is let go
    // before the folder is removed, as Windows removes no open file.
    if (lockAt(entry->path() / LOCK_NAME) == nullptr) {
      continue;
    }
    std::filesystem::remove_all(entry->path(), failure);
    if (failure) {
      IV_LOG_WARNING("cannot remove the cache {}: {}", entry->path().string(),
                     failure.message());
    }
  }
}

}  // namespace iv::platform
